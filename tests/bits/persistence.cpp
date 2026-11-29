#include "BitsTest.h"

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 5 && std::wstring_view(argv[1]) == L"create")
        {
            bits::Manager manager;
            bits::Job job = bits::Job::Create(manager, L"AtomDL process exit test",
                argv[2], argv[3], BG_JOB_PRIORITY_FOREGROUND, true);
            try
            {
                job.Resume();
                const ULONGLONG start = GetTickCount64();
                BG_JOB_PROGRESS progress{};
                do
                {
                    Require(GetTickCount64() - start < 15000, "Initial progress");
                    bits::Check(job.Native()->GetProgress(&progress), "GetProgress");
                    Sleep(50);
                } while (!progress.BytesTransferred);
                Require(job.State() != BG_JOB_STATE_TRANSFERRED, "Exit before transfer completes");
                const GUID id = job.Id();
                std::ofstream stream(argv[4], std::ios::binary);
                stream.write(reinterpret_cast<const char*>(&id), sizeof(id));
                Require(stream.good(), "Write GUID");
                std::cout << "creator_exit_bytes=" << progress.BytesTransferred << '\n';
            }
            catch (...) { job.Native()->Cancel(); throw; }
            return 0;
        }
        if (argc == 3 && std::wstring_view(argv[1]) == L"complete")
        {
            GUID id{};
            std::ifstream stream(argv[2], std::ios::binary);
            stream.read(reinterpret_cast<char*>(&id), sizeof(id));
            Require(stream.good(), "Read GUID");
            bits::Manager manager;
            bits::Job job = bits::Job::Get(manager, id);
            Require(job.State() == BG_JOB_STATE_TRANSFERRED, "Transferred before new controller");
            job.Complete();
            return 0;
        }
        HttpServer server(16 * 1024 * 1024, 20);
        const TestDirectory directory(L"bits-process");
        const std::filesystem::path destination = directory.path / L"payload.bin";
        const std::filesystem::path key = directory.path / L"job.guid";
        {
            ChildProcess child(argv[0], L"create \"" + server.Url() + L"\" \"" + destination.wstring() +
                L"\" \"" + key.wstring() + L"\"");
            child.Wait();
        }
        GUID id{};
        std::ifstream stream(key, std::ios::binary);
        stream.read(reinterpret_cast<char*>(&id), sizeof(id));
        Require(stream.good(), "Read GUID");
        {
            bits::Manager manager;
            bits::Job job = bits::Job::Get(manager, id);
            try
            {
                Require(WaitTransferred(job, 30000), "Transfer continued after creator exit");
                Require(!std::filesystem::exists(destination), "Not finalized while controller absent");
            }
            catch (...) { job.Native()->Cancel(); throw; }
        }
        {
            ChildProcess child(argv[0], L"complete \"" + key.wstring() + L"\"");
            child.Wait();
        }
        Verify(destination, server.Payload());
        std::cout << "bits_process_exit=passed reconnected_finalized=passed bytes=" << server.Payload().size() << '\n';
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
