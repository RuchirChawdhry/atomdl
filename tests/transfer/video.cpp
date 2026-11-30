#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include "BitsOnDemand.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <vfw.h>
#include <fstream>
#include <iostream>
#include <chrono>
#include <cstring>
#include <future>

namespace
{
std::uint32_t Read32(const std::vector<char>& bytes, std::size_t offset)
{
    Require(offset + 4 <= bytes.size(), "AVI field bounds");
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, 4);
    return value;
}
std::vector<char> MakeAvi()
{
    std::vector<char> bytes;
    const auto put = [&bytes](std::uint32_t value) {
        for (unsigned i=0;i<4;++i) bytes.push_back(static_cast<char>(value >> (8*i)));
    };
    const auto four = [&bytes](const char* value) { bytes.insert(bytes.end(), value, value+4); };
    const auto start = [&](const char* value) { four(value); const std::size_t position=bytes.size(); put(0); return position; };
    const auto end = [&](std::size_t position) {
        const std::uint32_t size=static_cast<std::uint32_t>(bytes.size()-position-4);
        std::memcpy(bytes.data()+position,&size,4);
        if (size%2) bytes.push_back(0);
    };
    const auto riff=start("RIFF"); four("AVI ");
    const auto hdrl=start("LIST"); four("hdrl");
    const auto avih=start("avih");
    for (std::uint32_t value : {100000U,160U,0U,0x10U,20U,0U,1U,16U,2U,2U,0U,0U,0U,0U}) put(value);
    end(avih);
    const auto strl=start("LIST"); four("strl");
    const auto strh=start("strh"); four("vids"); four("DIB ");
    for (std::uint32_t value : {0U,0U,0U,1U,10U,0U,20U,16U,0xffffffffU,0U,0U,0x00020002U}) put(value);
    end(strh);
    const auto strf=start("strf");
    for (std::uint32_t value : {40U,2U,2U,0x00180001U,0U,16U,0U,0U,0U,0U}) put(value);
    end(strf); end(strl); end(hdrl);
    const auto movi=start("LIST"); const std::size_t base=bytes.size(); four("movi");
    std::vector<std::uint32_t> offsets;
    for (unsigned frame=0;frame<20;++frame)
    {
        offsets.push_back(static_cast<std::uint32_t>(bytes.size()-base));
        const auto chunk=start("00db");
        for (unsigned y=0;y<2;++y)
        {
            for (unsigned x=0;x<2;++x) { bytes.push_back(static_cast<char>(frame)); bytes.push_back(static_cast<char>(x*60)); bytes.push_back(static_cast<char>(y*60)); }
            bytes.push_back(0); bytes.push_back(0);
        }
        end(chunk);
    }
    end(movi);
    const auto index=start("idx1");
    for (const auto offset:offsets) { four("00db"); put(0x10); put(offset); put(16); }
    end(index); end(riff);
    return bytes;
}
std::size_t Find(const std::vector<char>& bytes, const char* tag)
{
    const auto found=std::search(bytes.begin(),bytes.end(),tag,tag+4);
    Require(found!=bytes.end(),"AVI chunk missing");
    return static_cast<std::size_t>(found-bytes.begin());
}
}
int main(int argc,char** argv)
{
    try
    {
        const auto avi=MakeAvi();
        const TestDirectory directory(L"video");
        const auto path=directory.path/L"reference.avi";
        { std::ofstream file(path,std::ios::binary); file.write(avi.data(),static_cast<std::streamsize>(avi.size())); }
        AVIFileInit();
        PAVIFILE file=nullptr;
        Require(AVIFileOpenW(&file,path.c_str(),OF_READ,nullptr)==AVIERR_OK,"Open reference AVI");
        PAVISTREAM stream=nullptr;
        Require(AVIFileGetStream(file,&stream,streamtypeVIDEO,0)==AVIERR_OK,"Reference video stream");
        Require(AVIStreamLength(stream)==20,"Twenty video frames");
        PGETFRAME decoder=AVIStreamGetFrameOpen(stream,nullptr);
        Require(decoder!=nullptr,"Native AVI frame decoder");
        HttpServer server(avi);
        const auto index=Find(avi,"idx1"), movi=Find(avi,"movi");
        const auto retrieve=[](transfer::Engine engine, const transfer::Request& request) {
            return std::async(std::launch::async,[engine,request]{return transfer::Fetch(engine,request).body;}).get();
        };
        if (argc==2 && std::string_view(argv[1])=="on-demand")
        {
            // Keep the on-demand session on one MTA thread and verify its returned
            // pixels on the native AVI decoder's original apartment.
            struct Frame{unsigned timestamp;std::vector<char> pixels;double milliseconds;std::uint64_t transferred;};
            const auto frames=std::async(std::launch::async,[&]{
                transfer::Request request;request.url=server.Url(L"/video.avi");request.noProxy=true;
                transfer::BitsOnDemand reader(request);
                const auto entries=reader.Read({index+8,Read32(avi,index+4)});
                std::vector<Frame> result;
                for(unsigned timestamp:{1500U,100U,900U,1500U})
                {
                    const auto start=std::chrono::steady_clock::now();
                    const unsigned entry=timestamp/100*16;
                    auto pixels=reader.Read({movi+Read32(entries,entry+8)+8,Read32(entries,entry+12)});
                    result.push_back({timestamp,std::move(pixels),std::chrono::duration<double,std::milli>(
                        std::chrono::steady_clock::now()-start).count(),reader.NetworkBytes()});
                }
                Require(reader.RangeNotifications()>0,"Video range notifications");
                return result;
            }).get();
            for(const auto& frame:frames)
            {
                auto* dib=static_cast<BITMAPINFOHEADER*>(AVIStreamGetFrame(decoder,static_cast<LONG>(frame.timestamp/100)));
                Require(dib && dib->biBitCount==24 && dib->biWidth==2 && dib->biHeight==2,"Native decoded frame format");
                const auto* reference=reinterpret_cast<const char*>(dib)+dib->biSize;
                Require(frame.pixels.size()==16 && std::equal(frame.pixels.begin(),frame.pixels.end(),reference),"On-demand remote frame equals native decoder");
                std::cout<<"video_engine=bits_ondemand timestamp_ms="<<frame.timestamp<<" seek_ms="<<frame.milliseconds
                    <<" bits_transferred_bytes="<<frame.transferred<<" video_size="<<avi.size()<<'\n';
            }
            Require(frames.back().transferred==frames[frames.size()-2].transferred,"Cached video seek");
        }
        else for (auto engine:{transfer::Engine::Bits,transfer::Engine::WinHttp})
        {
            transfer::Request request; request.url=server.Url(L"/video.avi"); request.noProxy=true;
            request.range=transfer::Range{index+8,Read32(avi,index+4)};
            const auto entries=retrieve(engine,request);
            for (const unsigned timestamp:{1500U,100U,900U})
            {
                const unsigned frame=timestamp/100;
                const auto start=std::chrono::steady_clock::now();
                const unsigned entry=frame*16;
                request.range=transfer::Range{movi+Read32(entries,entry+8)+8,Read32(entries,entry+12)};
                const auto pixels=retrieve(engine,request);
                auto* dib=static_cast<BITMAPINFOHEADER*>(AVIStreamGetFrame(decoder,static_cast<LONG>(frame)));
                Require(dib && dib->biBitCount==24 && dib->biWidth==2 && dib->biHeight==2,"Native decoded frame format");
                const auto* reference=reinterpret_cast<const char*>(dib)+dib->biSize;
                Require(pixels.size()==16 && std::equal(pixels.begin(),pixels.end(),reference),"Remote frame equals native decoded frame");
                std::cout<<"video_engine="<<static_cast<unsigned>(engine)<<" timestamp_ms="<<timestamp<<" frame="<<frame
                    <<" bytes="<<pixels.size()<<" seek_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
            }
        }
        AVIStreamGetFrameClose(decoder); AVIStreamRelease(stream); AVIFileRelease(file); AVIFileExit();
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
