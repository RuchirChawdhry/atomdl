#include "HttpServer.h"
#include "BitsCallback.h"
#include "../../src/ipc/DatagramMailbox.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <iostream>
#include <cstring>

struct Event
{
    GUID id{};
    bits::Notification notification{};
    DWORD thread = 0;
};

int main()
{
    try
    {
        HttpServer server(4 * 1024 * 1024, 20);
        const TestDirectory directory(L"bits-callback");
        const std::wstring slot = LR"(\\.\mailslot\AtomDL\BitsTest-)" + std::to_wstring(GetCurrentProcessId());
        ipc::DatagramMailbox mailbox;
        mailbox.Open(slot.c_str());
        bits::Manager manager;
        bits::Job job = bits::Job::Create(manager, L"AtomDL callback experiment", server.Url(),
            directory.path / L"payload.bin", BG_JOB_PRIORITY_FOREGROUND, true);
        Microsoft::WRL::ComPtr<bits::Callback> callback;
        callback.Attach(new bits::Callback([slot](const GUID& id, bits::Notification type) {
            const Event event{id, type, GetCurrentThreadId()};
            ipc::Send(slot.c_str(), std::as_bytes(std::span(&event, 1)));
        }));
        try
        {
            bits::Register(job, callback.Get());
            job.Resume();
            unsigned modified = 0;
            bool transferred = false;
            const ULONGLONG start = GetTickCount64();
            while (!transferred && GetTickCount64() - start < 60000)
            {
                Require(WaitForSingleObject(mailbox.Event(), 5000) == WAIT_OBJECT_0, "Callback timeout");
                const ipc::Datagram bytes = mailbox.Take();
                mailbox.Arm();
                Require(bytes.size() == sizeof(Event), "Callback packet");
                Event event{};
                std::memcpy(&event, bytes.data(), sizeof(event));
                Require(IsEqualGUID(event.id, job.Id()), "Callback job identity");
                std::cout << "notification=" << static_cast<unsigned>(event.notification)
                    << " thread=" << event.thread << '\n';
                Require(event.notification != bits::Notification::Error, "BITS error callback");
                if (event.notification == bits::Notification::Modified) ++modified;
                transferred = event.notification == bits::Notification::Transferred;
            }
            Require(transferred, "Transferred callback");
            bits::Unregister(job);
            job.Complete();
            std::cout << "callback_transfer=passed modification_count=" << modified
                << " caller_thread=" << GetCurrentThreadId() << '\n';
        }
        catch (...) { job.Native()->SetNotifyInterface(nullptr); job.Native()->Cancel(); throw; }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
