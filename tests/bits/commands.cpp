#include "HttpServer.h"
#include "BitsWorker.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <fstream>
#include <iostream>

int main()
{
    try
    {
        HttpServer server;
        const TestDirectory directory(L"bits-command");
        ipc::DatagramMailbox events;
        const std::wstring output = ipc::BitsEventsSlot();
        events.Open(output.c_str());
        bits::Worker worker(output);
        ipc::BitsCommand command;
        command.operation = ipc::BitsOp::Create;
        command.id = 1;
        command.record.url = server.Url();
        command.record.destinationPath = (directory.path / L"payload.bin").wstring();
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        bool transferred = false, associated = false, completed = false;
        const ULONGLONG start = GetTickCount64();
        while (!completed && GetTickCount64() - start < 60000)
        {
            Require(WaitForSingleObject(events.Event(), 10000) == WAIT_OBJECT_0, "BITS event wait");
            const ipc::BitsEvent event = ipc::DecodeBitsEvent(events.Take());
            events.Arm();
            Require(event.type != ipc::BitsEventType::Error && event.id == 1, "BITS event");
            if (event.type == ipc::BitsEventType::Associated)
            {
                Require(event.state == BG_JOB_STATE_SUSPENDED, "Suspended association");
                associated = true;
                command.job = event.job;
                command.operation = ipc::BitsOp::Resume;
                ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
            }
            if (event.state == BG_JOB_STATE_TRANSFERRED && !transferred)
            {
                transferred = true;
                command.operation = ipc::BitsOp::Finalize;
                ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
            }
            if (event.state == BG_JOB_STATE_ACKNOWLEDGED) completed = true;
        }
        Require(associated && transferred && completed, "Complete command lifecycle");
        std::ifstream file(directory.path / L"payload.bin", std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        Require(bytes == server.Payload(), "Exact payload");
        std::cout << "bits_binary_commands_events=passed bytes=" << bytes.size() << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
