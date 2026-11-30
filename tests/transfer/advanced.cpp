#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include "../bits/BitsTest.h"
#include <bits5_0.h>
#include <netlistmgr.h>
#include <winhttp.h>
#include <chrono>
#include <future>
#include <iostream>
#include <numeric>
#include <fstream>
#include <syncstream>

using transfer::Engine;
using Clock=std::chrono::steady_clock;
const char* Name(Engine e){return e==Engine::Bits?"bits":"winhttp";}
transfer::Request Request(HttpServer& server,const wchar_t* path=L"/payload.bin")
{
    transfer::Request r; r.url=server.Url(path); r.noProxy=true; r.timeoutMs=30000; return r;
}
double Ms(Clock::time_point start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
void Exact(Engine e,const transfer::Request& r,const std::vector<char>& expected)
{
    const auto result=transfer::Fetch(e,r);
    Require(result.body==expected && result.bytes==expected.size(),"Exact response");
}
void Workload(Engine e,HttpServer& server,unsigned count,unsigned concurrency,const std::string& id)
{
    const auto start=Clock::now();
    std::atomic<unsigned> next{0};
    std::vector<std::future<void>> workers;
    for(unsigned i=0;i<concurrency;++i)
        workers.push_back(std::async(std::launch::async,[&]{
            for(;;){unsigned n=next++;if(n>=count)return;
                auto r=Request(server);r.url+=L"?id="+std::to_wstring(n);Exact(e,r,server.Payload());}
        }));
    for(auto& worker:workers)worker.get();
    std::osyncstream(std::cout)<<"experiment="<<id<<" engine="<<Name(e)<<" count="<<count
        <<" concurrency="<<concurrency<<" elapsed_ms="<<Ms(start)<<" peak_gets="<<server.peakGets<<'\n';
}
int wmain(int argc,wchar_t** argv)
{
    try
    {
        Require(argc>=2,"Specify E15-E26, throttle, or protocol URL");
        const std::wstring id=argv[1];
        if(id==L"child")
        {
            Require(argc==5,"Child engine URL size");
            transfer::Request r;r.url=argv[3];r.noProxy=true;
            const auto size=static_cast<std::size_t>(std::stoull(argv[4]));
            std::vector<char> expected(size);
            for(std::size_t i=0;i<size;++i)expected[i]=static_cast<char>((i*31+17)%251);
            Exact(std::wstring_view(argv[2])==L"bits"?Engine::Bits:Engine::WinHttp,r,expected);
        }
        else if(id==L"E15")
        {
            HttpServer server(1024);
            constexpr std::uint64_t total=100ULL*1024*1024*1024;
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                auto r=Request(server,L"/sparse");
                for(auto offset:{0ULL,4294967296ULL,total-4096})
                {
                    r.range=transfer::Range{offset,4096};
                    std::vector<char> expected(4096);
                    for(std::size_t i=0;i<expected.size();++i)expected[i]=static_cast<char>(((offset+i)*31+17)%251);
                    Exact(e,r,expected);
                    std::cout<<"engine="<<Name(e)<<" remote_size="<<total<<" offset="<<offset<<" bytes=4096\n";
                }
            }
        }
        else if(id==L"E16")
        {
            HttpServer server(8*1024*1024,2);
            TestDirectory dir(L"segments");
            for(unsigned count:{1U,2U,4U,8U})
            {
                for(auto e:{Engine::Bits,Engine::WinHttp})
                {
                    const auto start=Clock::now();
                    if(count==1)Exact(e,Request(server),server.Payload());
                    else if(e==Engine::WinHttp)
                    {
                        const auto file=dir.path/(std::to_wstring(count)+L".bin");
                        const auto result=transfer::SegmentedDownload(Request(server),file,{count,0});
                        Require(result.bytes==server.Payload().size(),"Segmented total");
                        Verify(file,server.Payload());
                    }
                    else
                    {
                        std::vector<std::future<transfer::Response>> tasks;
                        const std::size_t length=server.Payload().size()/count;
                        for(unsigned i=0;i<count;++i)
                        {
                            auto r=Request(server);r.range=transfer::Range{i*length,length};
                            tasks.push_back(std::async(std::launch::async,[r]{return transfer::Fetch(Engine::Bits,r);}));
                        }
                        std::vector<char> data;
                        for(auto& task:tasks){auto response=task.get();data.insert(data.end(),response.body.begin(),response.body.end());}
                        Require(data==server.Payload(),"Parallel BITS ranges");
                    }
                    std::cout<<"engine="<<Name(e)<<" segments="<<count<<" elapsed_ms="<<Ms(start)<<'\n';
                }
            }
        }
        else if(id==L"E17")
        {
            HttpServer server(8*1024*1024,2);
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                server.interruptions=0;auto r=Request(server,L"/interrupt");const auto start=Clock::now();
                bool resumed=false;
                try{Exact(e,r,server.Payload());resumed=true;}
                catch(const std::exception& error){std::cout<<"engine="<<Name(e)<<" first_error="<<error.what()<<'\n';}
                if(!resumed)Exact(e,r,server.Payload());
                Require(server.interruptions==1,"Injected interruption");
                std::cout<<"engine="<<Name(e)<<" native_recovered="<<resumed<<" elapsed_ms="<<Ms(start)<<'\n';
            }
        }
        else if(id==L"E18")
        {
            bits::Manager manager;
            HttpServer server(1024);
            TestDirectory dir(L"cost");
            TestJob job(manager,server.Url(),dir.path/L"cost.bin",BG_JOB_PRIORITY_HIGH);
            Microsoft::WRL::ComPtr<IBackgroundCopyJob5> options;
            bits::Check(job.job.Native()->QueryInterface(IID_PPV_ARGS(options.GetAddressOf())),"BITS cost options");
            BITS_JOB_PROPERTY_VALUE policy{},actual{};
            policy.Dword=BITS_COST_STATE_UNRESTRICTED;
            bits::Check(options->SetProperty(BITS_JOB_PROPERTY_ID_COST_FLAGS,policy),"Set cost policy");
            bits::Check(options->GetProperty(BITS_JOB_PROPERTY_ID_COST_FLAGS,&actual),"Get cost policy");
            Require(actual.Dword==policy.Dword,"Cost policy round trip");
            Microsoft::WRL::ComPtr<INetworkCostManager> cost;
            DWORD flags=0;
            const HRESULT hr=CoCreateInstance(CLSID_NetworkListManager,nullptr,CLSCTX_ALL,IID_PPV_ARGS(cost.GetAddressOf()));
            const HRESULT measured=SUCCEEDED(hr)?cost->GetCost(&flags,nullptr):hr;
            std::cout<<"bits_cost_policy="<<actual.Dword<<" network_cost_hresult="<<measured<<" network_cost_flags="<<flags<<'\n';
            job.job.Resume();
            const bool transferred=WaitTransferred(job.job,5000);
            std::cout<<"bits_completed_under_policy="<<transferred<<" state="<<job.job.State()<<'\n';
            if(transferred){job.job.Complete();Verify(job.path,server.Payload());}
            Exact(Engine::WinHttp,Request(server),server.Payload());
            std::cout<<"winhttp_completed=1 metered_network_not_forced=1\n";
        }
        else if(id==L"E19")
        {
            HttpServer server(8*1024*1024,3);
            HttpServer foreground(1024);
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                const auto baseline=Clock::now();
                Exact(e,Request(foreground),foreground.Payload());
                const double baselineMs=Ms(baseline);
                const std::wstring other=e==Engine::Bits?L"winhttp":L"bits";
                ChildProcess child(argv[0],L"child "+other+L" \""+server.Url()+L"\" "+std::to_wstring(server.Payload().size()));
                const auto deadline=Clock::now()+std::chrono::seconds(10);
                while(!server.activeGets && Clock::now()<deadline)Sleep(5);
                Require(server.activeGets>0,"Independent transfer active");
                const auto start=Clock::now();
                Exact(e,Request(foreground),foreground.Payload());
                const double competing=Ms(start);
                child.Wait();
                std::cout<<"foreground_engine="<<Name(e)<<" baseline_ms="<<baselineMs<<" competing_ms="<<competing
                    <<" contention_scope=loopback_processes\n";
            }
        }
        else if(id==L"E26")
        {
            HttpServer server(8*1024*1024,3);
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                const auto start=Clock::now();
                auto load=std::async(std::launch::async,[&]{Exact(e,Request(server),server.Payload());});
                const auto smallResource=Clock::now();
                Exact(e==Engine::Bits?Engine::WinHttp:Engine::Bits,Request(server),server.Payload());
                load.get();
                std::cout<<"experiment="<<(id==L"E19"?"E19":"E26")<<" primary="<<Name(e)
                    <<" competing_elapsed_ms="<<Ms(smallResource)<<" overall_ms="<<Ms(start)<<" peak_gets="<<server.peakGets<<'\n';
            }
        }
        else if(id==L"E20")
        {
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                const auto start=Clock::now();
                for(unsigned i=0;i<10;++i){HttpServer server(128);Workload(e,server,1000,16,"E20.batch");}
                std::cout<<"engine="<<Name(e)<<" requests=10000 elapsed_ms="<<Ms(start)<<'\n';
            }
        }
        else if(id==L"E21")
        {
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                for(bool reuse:{false,true})
                {
                    HttpServer server(1024);auto r=Request(server,L"/keepalive");r.reuseSession=reuse;
                    const auto start=Clock::now();
                    for(unsigned i=0;i<20;++i)Exact(e,r,server.Payload());
                    std::cout<<"engine="<<Name(e)<<" reuse_session="<<reuse<<" sockets="<<server.accepted
                        <<" elapsed_ms="<<Ms(start)<<'\n';
                }
            }
        }
        else if(id==L"E22" || id==L"protocol")
        {
            HttpServer server(1024);
            for(unsigned flags:{0U,1U,2U})
            {
                auto r=Request(server);r.enabledProtocols=flags;r.reuseSession=false;
                if(id==L"protocol"){Require(argc==3,"HTTPS URL required");r.url=argv[2];r.noProxy=false;r.requireProtocol=flags!=0;}
                const auto start=Clock::now();
                try
                {
                    const auto response=transfer::Fetch(Engine::WinHttp,r);
                    if(id==L"E22")Require(response.body==server.Payload(),"Protocol fixture bytes");
                    std::cout<<"requested_flags="<<flags<<" actual_flags="<<(response.protocolFlags?std::to_string(*response.protocolFlags):"unknown")
                        <<" status="<<response.status.value_or(0)<<" elapsed_ms="<<Ms(start)<<'\n';
                }
                catch(const std::exception& error)
                {
                    std::cout<<"requested_flags="<<flags<<" error="<<error.what()<<'\n';
                    if(flags==0)throw;
                }
            }
        }
        else if(id==L"E23")
        {
            HttpServer server(65536);
            auto r=Request(server,L"/chunked");r.dynamic=true;
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                std::vector<char> data;double first=-1;const auto start=Clock::now();
                auto response=transfer::Fetch(e,r,[&](std::span<const char> chunk){
                    if(first<0)first=Ms(start);data.insert(data.end(),chunk.begin(),chunk.end());
                });
                Require(data==server.Payload(),"Chunked payload");
                std::cout<<"engine="<<Name(e)<<" incremental="<<response.incremental<<" first_delivery_ms="<<first<<" elapsed_ms="<<Ms(start)<<'\n';
            }
        }
        else if(id==L"E24")
        {
            HttpServer server(1024);
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                auto r=Request(server,L"/conditional");Exact(e,r,server.Payload());
                r.headers=L"If-None-Match: \"atomdl-fixture\"\r\n";
                try
                {
                    const auto result=transfer::Fetch(e,r);
                    std::cout<<"engine="<<Name(e)<<" status="<<result.status.value_or(0)<<" body_bytes="<<result.bytes<<'\n';
                    if(e==Engine::WinHttp)Require(result.status==304 && result.bytes==0,"Conditional 304");
                }
                catch(const std::exception& error){if(e==Engine::WinHttp)throw;std::cout<<"bits_conditional_error="<<error.what()<<'\n';}
            }
        }
        else if(id==L"E25")
        {
            HttpServer large(8*1024*1024,3), smallResource(128);
            for(auto e:{Engine::Bits,Engine::WinHttp})
            {
                auto longTask=std::async(std::launch::async,[&]{Exact(e,Request(large),large.Payload());});
                Workload(e,smallResource,100,8,"E25.smallResource");
                longTask.get();
            }
        }
        else if(id==L"throttle")
        {
            HttpServer server(512*1024);
            auto r=Request(server);r.bytesPerSecond=256*1024;
            const auto start=Clock::now();Exact(Engine::WinHttp,r,server.Payload());
            const double elapsed=Ms(start);
            Require(elapsed>=1900,"WinHTTP cap enforced");
            std::cout<<"cap_bytes_per_sec="<<r.bytesPerSecond<<" elapsed_ms="<<elapsed<<'\n';
        }
        else throw std::invalid_argument("Unknown experiment");
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
