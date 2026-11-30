#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include "BitsOnDemand.h"
#include <psapi.h>
#include <chrono>
#include <future>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <atomic>
#include <algorithm>
#include <string_view>
#include <cmath>

using Clock=std::chrono::steady_clock;
using transfer::Engine;
using transfer::BitsCompletion;
using transfer::BitsDelivery;

void Require(bool condition,const char* message)
{
    if(!condition)throw std::runtime_error(message);
}
double Ms(Clock::time_point start)
{
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
transfer::Request Request(HttpServer& server)
{
    transfer::Request request;
    request.url=server.Url();
    request.noProxy=true;
    request.timeoutMs=30000;
    return request;
}
std::uint64_t Cpu()
{
    FILETIME created{},exited{},kernel{},user{};
    Require(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)!=0,"Process CPU");
    ULARGE_INTEGER k{},u{};
    k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;
    u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
    return k.QuadPart+u.QuadPart;
}
struct Profile
{
    const char* name;
    Engine engine;
    BitsCompletion completion;
    BitsDelivery delivery;
};
constexpr Profile profiles[]={
    {"bits_poll_final",Engine::Bits,BitsCompletion::PollingBaseline,BitsDelivery::Finalized},
    {"bits_callback_final",Engine::Bits,BitsCompletion::Callback,BitsDelivery::Finalized},
    {"bits_callback_temp",Engine::Bits,BitsCompletion::Callback,BitsDelivery::Temporary},
    {"bits_poll_temp",Engine::Bits,BitsCompletion::PollingBaseline,BitsDelivery::Temporary},
    {"winhttp",Engine::WinHttp,BitsCompletion::Callback,BitsDelivery::Finalized}
};
struct Sample
{
    double elapsed=0,first=0;
    unsigned notifications=0,queries=0;
};
void Measure(const std::string& workload,const Profile& profile,HttpServer& server,
    unsigned count,unsigned concurrency,unsigned round)
{
    auto request=Request(server);
    request.bitsCompletion=profile.completion;
    request.bitsDelivery=profile.delivery;
    std::vector<Sample> samples(count);
    std::atomic<unsigned> next{0};
    const auto cpu=Cpu();
    const auto start=Clock::now();
    std::vector<std::future<void>> workers;
    for(unsigned worker=0;worker<concurrency;++worker)
        workers.push_back(std::async(std::launch::async,[&]{
            for(;;)
            {
                const unsigned index=next++;
                if(index>=count)return;
                auto current=request;
                current.url+=L"?request="+std::to_wstring(round)+L"-"+std::to_wstring(index);
                auto& sample=samples[index];
                const auto began=Clock::now();
                std::vector<char> bytes;
                bytes.reserve(server.Payload().size());
                const auto response=transfer::Fetch(profile.engine,current,[&](std::span<const char> data){
                    if(bytes.empty())sample.first=Ms(began);
                    bytes.insert(bytes.end(),data.begin(),data.end());
                });
                sample.elapsed=Ms(began);
                sample.notifications=response.bitsNotifications;
                sample.queries=response.bitsStateQueries;
                Require(bytes==server.Payload() && response.bytes==bytes.size(),"Exact payload");
                if(profile.engine==Engine::Bits && profile.completion==BitsCompletion::Callback)
                    Require(sample.notifications>0 && sample.queries==1,"Native terminal callback and single state query");
                if(profile.engine==Engine::Bits && profile.completion==BitsCompletion::PollingBaseline)
                    Require(sample.notifications==0 && sample.queries>0,"Polling control");
            }
        }));
    for(auto& worker:workers)worker.get();
    const auto elapsed=Ms(start);
    std::vector<double> times,first;
    unsigned notifications=0,queries=0;
    for(const auto& sample:samples)
    {
        times.push_back(sample.elapsed);first.push_back(sample.first);
        notifications+=sample.notifications;queries+=sample.queries;
    }
    std::sort(times.begin(),times.end());std::sort(first.begin(),first.end());
    const auto percentile=[](const std::vector<double>& data,unsigned p){return data[(data.size()*p+99)/100-1];};
    PROCESS_MEMORY_COUNTERS memory{sizeof(memory)};
    Require(GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory))!=0,"Process memory");
    const auto total=static_cast<std::uint64_t>(count)*server.Payload().size();
    std::cout<<std::setprecision(9)<<"{\"experiment\":\""<<workload<<"\",\"engine\":\""<<profile.name
        <<"\",\"round\":"<<round<<",\"requests\":"<<count<<",\"concurrency\":"<<concurrency
        <<",\"elapsed_ms\":"<<elapsed<<",\"median_ms\":"<<percentile(times,50)
        <<",\"p95_ms\":"<<percentile(times,95)<<",\"p99_ms\":"<<percentile(times,99)
        <<",\"first_delivery_median_ms\":"<<percentile(first,50)
        <<",\"bytes\":"<<total<<",\"throughput_mib_s\":"<<total/1048576.0/(elapsed/1000.0)
        <<",\"client_fixture_cpu_ms\":"<<(Cpu()-cpu)/10000.0
        <<",\"process_peak_working_set\":"<<memory.PeakWorkingSetSize
        <<",\"callbacks\":"<<notifications<<",\"state_queries\":"<<queries<<"}\n";
}
void Benchmark(const std::string& workload,std::size_t bytes,unsigned count,unsigned concurrency,unsigned rounds)
{
    // Rotate the order and use a fresh identical endpoint for every profile.
    for(unsigned round=0;round<rounds;++round)
        for(unsigned i=0;i<std::size(profiles);++i)
        {
            const auto& profile=profiles[(i+round)%std::size(profiles)];
            HttpServer server(bytes);
            Measure(workload,profile,server,count,concurrency,round+1);
        }
}
void OnDemand()
{
    HttpServer server(16*1024*1024);
    const auto began=Clock::now();
    transfer::BitsOnDemand reader(Request(server));
    const transfer::Range requests[]={{12*1024*1024,65536},{65536,65536},{8*1024*1024,65536},{12*1024*1024,65536}};
    for(unsigned i=0;i<std::size(requests);++i)
    {
        const auto range=requests[i];
        const auto prior=reader.NetworkBytes();
        const auto start=Clock::now();
        const auto bytes=reader.Read(range);
        Require(bytes.size()==range.length &&
            std::equal(bytes.begin(),bytes.end(),server.Payload().begin()+static_cast<std::ptrdiff_t>(range.offset)),"Exact on-demand bytes");
        const auto network=reader.NetworkBytes();
        if(i==3)Require(network==prior,"Repeated seek must not redownload");
        std::cout<<"{\"experiment\":\"O03_seek\",\"engine\":\"bits_ondemand\",\"offset\":"<<range.offset
            <<",\"bytes\":"<<bytes.size()<<",\"elapsed_ms\":"<<Ms(start)<<",\"bits_transferred_bytes\":"<<network
            <<",\"range_callbacks\":"<<reader.RangeNotifications()<<",\"filled_ranges\":"<<reader.Filled().size()<<"}\n";
    }
    Require(reader.NetworkBytes()<server.Payload().size(),"On-demand session must not download entire resource");
    Require(reader.RangeNotifications()>0,"Native range callbacks observed");
    std::cout<<"on_demand_total_ms="<<Ms(began)<<" http_range_requests="<<server.ranges<<'\n';
}
void Cancellation()
{
    HttpServer server(16*1024*1024,25);
    auto request=Request(server);
    std::stop_source cancellation;
    request.stop=cancellation.get_token();
    const auto start=Clock::now();
    auto worker=std::async(std::launch::async,[&]{
        try{transfer::Fetch(Engine::Bits,request);}
        catch(const std::runtime_error& error){return std::string(error.what());}
        return std::string("unexpected success");
    });
    const auto deadline=Clock::now()+std::chrono::seconds(10);
    while(!server.activeGets && Clock::now()<deadline)Sleep(5);
    Require(server.activeGets>0,"Active BITS GET");
    cancellation.request_stop();
    const auto result=worker.get();
    Require(result=="BITS request cancelled","Native event cancellation");
    std::cout<<"callback_cancellation=passed elapsed_ms="<<Ms(start)<<'\n';
}
int main(int argc,char** argv)
{
    try
    {
        Require(argc==2,"Specify callbacks, delivery, on-demand, cancel, latency, bulk or throughput");
        const std::string mode=argv[1];
        if(mode=="callbacks")
        {
            HttpServer server(1024);
            Measure("O01_callbacks",profiles[1],server,20,4,1);
        }
        else if(mode=="delivery")
        {
            HttpServer server(8*1024*1024);
            Measure("O02_delivery",profiles[1],server,3,1,1);
            Measure("O02_delivery",profiles[2],server,3,1,1);
            auto request=Request(server);
            request.range=transfer::Range{1048576,4096};
            request.bitsDelivery=BitsDelivery::Temporary;
            const auto response=transfer::Fetch(Engine::Bits,request);
            Require(response.body.size()==4096 && std::equal(response.body.begin(),response.body.end(),
                server.Payload().begin()+1048576),"Exact temporary range bytes");
        }
        else if(mode=="on-demand")OnDemand();
        else if(mode=="cancel")Cancellation();
        else if(mode=="latency")Benchmark("O04_1KiB",1024,30,1,3);
        else if(mode=="bulk")Benchmark("O05_1000_resources",128,1000,16,1);
        else if(mode=="throughput")Benchmark("O06_8MiB",8*1024*1024,5,1,3);
        else throw std::invalid_argument("Unknown optimization experiment");
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
