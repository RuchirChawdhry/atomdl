#include "HttpServer.h"
#include "BitsWorker.h"
#include "BitsJob.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <iostream>

int main()
{
    try
    {
        HttpServer server;
        const TestDirectory directory(L"bits-reconnect");
        const std::wstring scope = bits::CatalogScope(directory.path);
        ipc::BitsCommand command;
        command.operation = ipc::BitsOp::Reconnect;
        command.id = 1;
        command.record.url = server.Url();
        command.record.destinationPath = (directory.path / L"payload.bin").wstring();
        {
            bits::Manager manager;
            bits::Job job = bits::Job::Create(manager, L"AtomDL " + scope + L" 1",
                command.record.url, command.record.destinationPath, BG_JOB_PRIORITY_FOREGROUND, true);
            command.record.bitsJobId = job.Id();
            command.job = job.Id();
        }
        ipc::DatagramMailbox events;
        events.Open(ipc::BitsEventsSlot().c_str());
        {
            bits::Worker worker(ipc::BitsEventsSlot(), scope);
            ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
            Require(WaitForSingleObject(events.Event(), 10000) == WAIT_OBJECT_0, "Reconnect event");
            const ipc::BitsEvent event = ipc::DecodeBitsEvent(events.Take());
            events.Arm();
            Require(event.type == ipc::BitsEventType::Reconnected &&
                IsEqualGUID(event.job, command.job) && event.state == BG_JOB_STATE_SUSPENDED, "Reconnected job");
            command.operation = ipc::BitsOp::Cancel;
            ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        }
        std::cout << "bits_reconnect_guid=passed suspended_preserved=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
