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
#include <cstring>
#include <type_traits>
#include <thread>
#include <memory>
#include "../../src/ipc/DatagramMailbox.h"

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

namespace
{
struct MailCommand { std::uint32_t sequence; };
struct MailResult { std::uint64_t bytes; std::uint32_t sequence; std::uint32_t ok; };
static_assert(sizeof(MailCommand)==4 && sizeof(MailResult)==16);
enum class Route { Direct, OneShot, Persistent, Borrowed };
template<Route route> constexpr const char* RouteName()
{
    if constexpr(route==Route::Direct)return "direct";
    if constexpr(route==Route::OneShot)return "mailslot_oneshot_copy";
    if constexpr(route==Route::Persistent)return "mailslot_persistent_copy";
    return "mailslot_persistent_view";
}
template<Route route,class T> void SendDatagram(const std::wstring& slot,const ipc::DatagramSender* sender,const T& value)
{
    static_assert(std::is_trivially_copyable_v<T>);
    const auto bytes=std::as_bytes(std::span{&value,1});
    if constexpr(route==Route::OneShot)ipc::Send(slot.c_str(),bytes);
    else sender->Write(bytes);
}
template<Route route,class T> T ReceiveMessage(ipc::DatagramMailbox& mailbox)
{
    static_assert(std::is_trivially_copyable_v<T>);
    Require(WaitForSingleObject(mailbox.Event(),60000)==WAIT_OBJECT_0,"Mailslot receive deadline");
    T result{};
    if constexpr(route==Route::Borrowed)
    {
        const auto bytes=mailbox.TakeView();
        Require(bytes.size()==sizeof(T),"Mailslot message size");
        std::memcpy(&result,bytes.data(),sizeof(result));
    }
    else
    {
        const auto bytes=mailbox.Take();
        Require(bytes.size()==sizeof(T),"Mailslot message size");
        std::memcpy(&result,bytes.data(),sizeof(result));
    }
    mailbox.Arm();
    return result;
}
MailResult FetchMessage(const Profile& profile,const transfer::Request& request,HttpServer& server,std::uint32_t sequence)
{
    auto current=request;
    current.url+=L"?resource="+std::to_wstring(sequence);
    const auto response=transfer::Fetch(profile.engine,current);
    Require(response.body==server.Payload() && response.bytes==response.body.size(),"Mailslot benchmark exact bytes");
    return {response.bytes,sequence,1};
}
template<Route route> void MeasureMessaging(const char* workload,const Profile& profile,HttpServer& server,
    unsigned count,unsigned concurrency,unsigned round)
{
    auto request=Request(server);
    request.bitsCompletion=profile.completion;
    request.bitsDelivery=profile.delivery;
    std::vector<double> times(count);
    std::vector<std::future<void>> clients;
    std::atomic<unsigned> next{0};
    std::atomic<std::uint64_t> total{0};
    const auto cpu=Cpu();
    const auto began=Clock::now();
    for(unsigned worker=0;worker<concurrency;++worker)
        clients.push_back(std::async(std::launch::async,[&,worker]{
            const std::wstring prefix=LR"(\\.\mailslot\AtomDL\Benchmark-)" +
                std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(worker);
            const auto commands=prefix+L"-commands",results=prefix+L"-results";
            ipc::DatagramMailbox commandBox,resultBox;
            std::future<void> receiver;
            std::unique_ptr<ipc::DatagramSender> commandSender,resultSender;
            if constexpr(route!=Route::Direct)
            {
                commandBox.Open(commands.c_str());
                resultBox.Open(results.c_str());
                if constexpr(route==Route::Persistent || route==Route::Borrowed)
                {
                    commandSender=std::make_unique<ipc::DatagramSender>(commands.c_str());
                    resultSender=std::make_unique<ipc::DatagramSender>(results.c_str());
                }
                receiver=std::async(std::launch::async,[&]{
                    for(;;)
                    {
                        auto command=ReceiveMessage<route,MailCommand>(commandBox);
                        if(command.sequence==UINT32_MAX)return;
                        MailResult result{0,command.sequence,0};
                        try{result=FetchMessage(profile,request,server,command.sequence);}
                        catch(const std::exception& error){std::cerr<<"Fetch worker: "<<error.what()<<'\n';}
                        SendDatagram<route>(results,resultSender.get(),result);
                    }
                });
            }
            try
            {
                for(;;)
                {
                    const unsigned index=next++;
                    if(index>=count)break;
                    const auto start=Clock::now();
                    MailResult result{};
                    if constexpr(route!=Route::Direct)
                    {
                        SendDatagram<route>(commands,commandSender.get(),MailCommand{index});
                        result=ReceiveMessage<route,MailResult>(resultBox);
                    }
                    else result=FetchMessage(profile,request,server,index);
                    times[index]=Ms(start);
                    Require(result.ok==1 && result.sequence==index && result.bytes==server.Payload().size(),"Matching completion");
                    total+=result.bytes;
                }
            }
            catch(...)
            {
                if constexpr(route!=Route::Direct){SendDatagram<route>(commands,commandSender.get(),MailCommand{UINT32_MAX});receiver.get();}
                throw;
            }
            if constexpr(route!=Route::Direct){SendDatagram<route>(commands,commandSender.get(),MailCommand{UINT32_MAX});receiver.get();}
        }));
    for(auto& client:clients)client.get();
    const double elapsed=Ms(began);
    std::sort(times.begin(),times.end());
    const auto percentile=[&](unsigned p){return times[(times.size()*p+99)/100-1];};
    const auto bytes=total.load();
    std::cout<<std::setprecision(9)<<"{\"experiment\":\""<<workload<<"\",\"engine\":\""<<profile.name
        <<"\",\"transport\":\""<<RouteName<route>()<<"\",\"round\":"<<round
        <<",\"requests\":"<<count<<",\"concurrency\":"<<concurrency<<",\"elapsed_ms\":"<<elapsed
        <<",\"median_ms\":"<<percentile(50)<<",\"p95_ms\":"<<percentile(95)<<",\"p99_ms\":"<<percentile(99)
        <<",\"bytes\":"<<bytes<<",\"throughput_mib_s\":"<<bytes/1048576.0/(elapsed/1000.0)
        <<",\"client_fixture_cpu_ms\":"<<(Cpu()-cpu)/10000.0
        <<",\"request_datagram_bytes\":"<<(route!=Route::Direct?sizeof(MailCommand):0)
        <<",\"completion_datagram_bytes\":"<<(route!=Route::Direct?sizeof(MailResult):0)<<"}\n";
}
void MessagingBenchmark(const char* workload,std::size_t size,unsigned count,unsigned concurrency,unsigned rounds)
{
    for(unsigned round=0;round<rounds;++round)
        for(unsigned p:{1U,2U,4U})
            for(unsigned order=0;order<4;++order)
            {
                HttpServer server(size);
                switch(static_cast<Route>((round+order)%4))
                {
                    case Route::Direct: MeasureMessaging<Route::Direct>(workload,profiles[p],server,count,concurrency,round+1);break;
                    case Route::OneShot: MeasureMessaging<Route::OneShot>(workload,profiles[p],server,count,concurrency,round+1);break;
                    case Route::Persistent: MeasureMessaging<Route::Persistent>(workload,profiles[p],server,count,concurrency,round+1);break;
                    case Route::Borrowed: MeasureMessaging<Route::Borrowed>(workload,profiles[p],server,count,concurrency,round+1);break;
                }
            }
}
template<Route route> void RawMessaging(unsigned round)
{
    constexpr unsigned count=10000;
    const std::wstring prefix=LR"(\\.\mailslot\AtomDL\RoundTrip-)"+std::to_wstring(GetCurrentProcessId());
    const auto commands=prefix+L"-commands",results=prefix+L"-results";
    ipc::DatagramMailbox commandBox,resultBox;
    commandBox.Open(commands.c_str());
    resultBox.Open(results.c_str());
    std::unique_ptr<ipc::DatagramSender> commandSender,resultSender;
    if constexpr(route!=Route::OneShot)
    {
        commandSender=std::make_unique<ipc::DatagramSender>(commands.c_str());
        resultSender=std::make_unique<ipc::DatagramSender>(results.c_str());
    }
    auto worker=std::async(std::launch::async,[&]{
        for(unsigned i=0;i<count;++i)
        {
            const auto message=ReceiveMessage<route,MailCommand>(commandBox);
            SendDatagram<route>(results,resultSender.get(),MailResult{0,message.sequence,1});
        }
    });
    std::vector<double> latency(count);
    const auto start=Clock::now();
    for(unsigned i=0;i<count;++i)
    {
        const auto began=Clock::now();
        SendDatagram<route>(commands,commandSender.get(),MailCommand{i});
        const auto response=ReceiveMessage<route,MailResult>(resultBox);
        latency[i]=Ms(began);
        Require(response.sequence==i && response.ok==1,"Exact IPC round trip");
    }
    worker.get();
    const auto elapsed=Ms(start);
    std::sort(latency.begin(),latency.end());
    std::cout<<std::setprecision(9)<<"{\"experiment\":\"IPC_raw_roundtrip\",\"engine\":\"none\",\"transport\":\""
        <<RouteName<route>()<<"\",\"round\":"<<round<<",\"requests\":"<<count<<",\"elapsed_ms\":"<<elapsed
        <<",\"median_ms\":"<<latency[count/2-1]<<",\"p95_ms\":"<<latency[count*95/100-1]
        <<",\"p99_ms\":"<<latency[count*99/100-1]<<",\"roundtrips_per_second\":"<<count*1000.0/elapsed<<"}\n";
}
void RawBenchmark()
{
    for(unsigned round=0;round<3;++round)
        for(unsigned order=0;order<3;++order)
            switch((round+order)%3)
            {
                case 0:RawMessaging<Route::OneShot>(round+1);break;
                case 1:RawMessaging<Route::Persistent>(round+1);break;
                case 2:RawMessaging<Route::Borrowed>(round+1);break;
            }
}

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
        else if(mode=="ipc-latency")MessagingBenchmark("IPC_1KiB",1024,30,1,3);
        else if(mode=="ipc-throughput")MessagingBenchmark("IPC_8MiB",8*1024*1024,5,1,3);
        else if(mode=="ipc-raw")RawBenchmark();
        else if(mode=="ipc-bulk")MessagingBenchmark("IPC_1000_resources",128,1000,16,1);
        else throw std::invalid_argument("Unknown optimization experiment");
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
