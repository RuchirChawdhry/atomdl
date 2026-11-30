#include "BitsOnDemand.h"
#include "BitsFetchSupport.h"
#include <bits5_0.h>
#include <limits>

namespace transfer
{
struct BitsOnDemand::Impl
{
    bits::Manager manager;
    detail::TemporaryFile destination;
    detail::ScopedJob scoped;
    Microsoft::WRL::ComPtr<IBackgroundCopyFile> file;
    Microsoft::WRL::ComPtr<IBackgroundCopyFile6> ranges;
    std::unique_ptr<detail::Subscription> subscription;
    Request request;

    Impl(const Request& input, unsigned interval) : request(input)
    {
        if (request.dynamic || request.bitsUploadReply || !request.body.empty() || request.range ||
            request.method != L"GET")
            throw std::invalid_argument("BITS on-demand requires a static GET without an initial range");
        GUID id{};
        bits::Check(manager.Native()->CreateJob(L"AtomDL on-demand", BG_JOB_TYPE_DOWNLOAD,
            &id, scoped.job.GetAddressOf()), "Create on-demand job");
        auto* job = scoped.job.Get();
        bits::Check(job->SetPriority(BG_JOB_PRIORITY_FOREGROUND), "SetPriority");
        if (request.noProxy)
            bits::Check(job->SetProxySettings(BG_JOB_PROXY_USAGE_NO_PROXY, nullptr, nullptr), "SetProxySettings");
        Microsoft::WRL::ComPtr<IBackgroundCopyJob5> extended;
        bits::Check(scoped.job.As(&extended), "BITS Job5");
        BITS_JOB_PROPERTY_VALUE property{};
        property.Enable = TRUE;
        bits::Check(extended->SetProperty(BITS_JOB_PROPERTY_ON_DEMAND_MODE, property), "Enable on-demand mode");
        property.Dword = interval;
        bits::Check(extended->SetProperty(BITS_JOB_PROPERTY_MINIMUM_NOTIFICATION_INTERVAL_MS, property),
            "Set range notification interval");
        if (!request.headers.empty())
        {
            Microsoft::WRL::ComPtr<IBackgroundCopyJobHttpOptions> options;
            bits::Check(scoped.job.As(&options), "BITS HTTP options");
            bits::Check(options->SetCustomHeaders(request.headers.c_str()), "SetCustomHeaders");
        }
        bits::Check(job->AddFile(request.url.c_str(), destination.path.c_str()), "Add on-demand file");
        file = detail::FirstFile(job);
        bits::Check(file.As(&ranges), "BITS File6");
        subscription = std::make_unique<detail::Subscription>(job, true);
    }

    std::vector<Range> Filled() const
    {
        DWORD count = 0;
        BG_FILE_RANGE* raw = nullptr;
        bits::Check(ranges->GetFilledFileRanges(&count, &raw), "GetFilledFileRanges");
        const std::unique_ptr<BG_FILE_RANGE, decltype(&CoTaskMemFree)> owner(raw, CoTaskMemFree);
        std::vector<Range> result;
        for (DWORD i=0; i<count; ++i) result.push_back({raw[i].InitialOffset, raw[i].Length});
        return result;
    }

    bool Contains(Range requested) const
    {
        for (const Range& range : Filled())
            if (range.offset <= requested.offset && requested.offset - range.offset <= range.length &&
                requested.length <= range.length - (requested.offset - range.offset)) return true;
        return false;
    }

    std::vector<char> Read(Range requested)
    {
        if (!requested.length || requested.offset > static_cast<std::uint64_t>((std::numeric_limits<LONGLONG>::max)()) ||
            requested.length > static_cast<std::uint64_t>((std::numeric_limits<LONGLONG>::max)()) - requested.offset ||
            requested.length > (std::numeric_limits<std::size_t>::max)())
            throw std::invalid_argument("Invalid on-demand range");
        detail::Event cancellation(true);
        const std::stop_callback cancel(request.stop, [&]{ SetEvent(cancellation.value); });
        if (request.stop.stop_requested()) throw std::runtime_error("BITS request cancelled");
        auto* job = scoped.job.Get();
        BG_FILE_RANGE native{requested.offset, requested.length};
        bits::Check(ranges->RequestFileRanges(1, &native), "RequestFileRanges");
        if (!Contains(requested))
        {
            BG_JOB_STATE state{};
            bits::Check(job->GetState(&state), "Get on-demand job state");
            if (state == BG_JOB_STATE_SUSPENDED)
                bits::Check(job->Resume(), "Resume on-demand job");
            const ULONGLONG deadline = GetTickCount64() + request.timeoutMs;
            while (!Contains(requested))
            {
                if (!detail::WaitChange(*subscription->state, cancellation.value, deadline))
                {
                    // A missing range notification must not authorize reading a hole.
                    if (Contains(requested)) break;
                    bits::Check(job->GetState(&state), "Get on-demand timeout state");
                    detail::ThrowJobError(job, state);
                }
                bits::Check(job->GetState(&state), "Get on-demand notification state");
                if (state == BG_JOB_STATE_ERROR) detail::ThrowJobError(job, state);
            }
        }
        detail::ReadHandle input(detail::TemporaryName(file.Get()));
        std::vector<char> bytes;
        bytes.reserve(static_cast<std::size_t>(requested.length));
        input.Read(requested.offset, requested.length, [&](std::span<const char> chunk) {
            if (request.stop.stop_requested()) throw std::runtime_error("BITS request cancelled");
            bytes.insert(bytes.end(), chunk.begin(), chunk.end());
        });
        // Recheck coverage after reading: never return a range that BITS invalidated.
        if (!Contains(requested)) throw std::runtime_error("BITS range invalidated during read");
        return bytes;
    }
};
BitsOnDemand::BitsOnDemand(const Request& request,unsigned interval) : impl(std::make_unique<Impl>(request,interval)) {}
BitsOnDemand::~BitsOnDemand() = default;
std::vector<char> BitsOnDemand::Read(Range range) { return impl->Read(range); }
std::vector<Range> BitsOnDemand::Filled() const { return impl->Filled(); }
std::uint64_t BitsOnDemand::NetworkBytes() const
{
    BG_FILE_PROGRESS progress{};
    bits::Check(impl->file->GetProgress(&progress), "Get on-demand progress");
    return progress.BytesTransferred;
}
unsigned BitsOnDemand::RangeNotifications() const { return impl->subscription->state->ranges.load(); }
}
