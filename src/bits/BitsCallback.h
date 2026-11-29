#pragma once
#include "BitsJob.h"
#include <atomic>
#include <functional>

namespace bits
{
enum class Notification : std::uint32_t { Modified, Transferred, Error };

class Callback final : public IBackgroundCopyCallback
{
public:
    using Handler = std::function<void(const GUID&, Notification)>;
    explicit Callback(Handler handler) : handler(std::move(handler)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** result) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE JobTransferred(IBackgroundCopyJob* job) override;
    HRESULT STDMETHODCALLTYPE JobError(IBackgroundCopyJob* job, IBackgroundCopyError*) override;
    HRESULT STDMETHODCALLTYPE JobModification(IBackgroundCopyJob* job, DWORD) override;
private:
    HRESULT Notify(IBackgroundCopyJob* job, Notification notification);
    std::atomic<ULONG> references{1};
    Handler handler;
};

void Register(Job& job, IBackgroundCopyCallback* callback);
void Unregister(Job& job);
}
