#include "AtomMessage.h"
#include "GlobalAccess.h"
#include "../../src/ipc/DatagramMailbox.h"
#include "../esent/ChildProcess.h"
#include <cstring>
#include <iostream>
int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (const int access = GlobalExperimentAccess()) return access;
        atoms::Atom command(atoms::Scope::Global, L"AtomDL.Experimental.Progress");
        atoms::Atom component(atoms::Scope::Global, L"AtomDL.Experimental.UI");
        if (argc == 2)
        {
            const atoms::Message message{command.Id(), component.Id(), 42, 63};
            ipc::Send(argv[1], std::as_bytes(std::span(&message, 1)));
            return 0;
        }
        const std::wstring slot = LR"(\\.\mailslot\AtomDL\AtomExperiment-)" + std::to_wstring(GetCurrentProcessId());
        ipc::DatagramMailbox mailbox;
        mailbox.Open(slot.c_str());
        ChildProcess sender(argv[0], slot);
        sender.Wait();
        Require(WaitForSingleObject(mailbox.Event(), 5000) == WAIT_OBJECT_0, "Message");
        const auto bytes = mailbox.Take();
        Require(bytes.size() == sizeof(atoms::Message), "Size");
        atoms::Message message{};
        std::memcpy(&message, bytes.data(), sizeof(message));
        Require(message.command == command.Id() && message.component == component.Id() &&
            message.downloadId == 42 && message.value == 63, "Symbolic binary message");
        std::cout << "atom_mailslot_cross_process=passed bytes=" << sizeof(message) << '\n';
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
