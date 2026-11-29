#include "BitsCallback.h"

namespace bits
{
HRESULT Callback::QueryInterface(REFIID iid, void** result)
{
    if (!result) return E_POINTER;
    *result = nullptr;
    if (iid != __uuidof(IUnknown) && iid != __uuidof(IBackgroundCopyCallback))
        return E_NOINTERFACE;
    *result = static_cast<IBackgroundCopyCallback*>(this);
    AddRef();
    return S_OK;
}
ULONG Callback::AddRef() { return ++references; }
ULONG Callback::Release()
{
    const ULONG count = --references;
    if (!count) delete this;
    return count;
}
HRESULT Callback::Notify(IBackgroundCopyJob* job, Notification notification)
{
    GUID id{};
    const HRESULT result = job->GetId(&id);
    if (FAILED(result)) return result;
    try { handler(id, notification); }
    catch (...) { return E_FAIL; }
    return S_OK;
}
HRESULT Callback::JobTransferred(IBackgroundCopyJob* job) { return Notify(job, Notification::Transferred); }
HRESULT Callback::JobError(IBackgroundCopyJob* job, IBackgroundCopyError*) { return Notify(job, Notification::Error); }
HRESULT Callback::JobModification(IBackgroundCopyJob* job, DWORD) { return Notify(job, Notification::Modified); }

void Register(Job& job, IBackgroundCopyCallback* callback)
{
    Check(job.Native()->SetNotifyInterface(callback), "SetNotifyInterface");
    Check(job.Native()->SetNotifyFlags(BG_NOTIFY_JOB_TRANSFERRED | BG_NOTIFY_JOB_ERROR |
        BG_NOTIFY_JOB_MODIFICATION), "SetNotifyFlags");
}
void Unregister(Job& job)
{
    Check(job.Native()->SetNotifyInterface(nullptr), "Clear callback");
}
}
