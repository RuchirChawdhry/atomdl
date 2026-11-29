#include "DatabasePaths.h"
#include "EsentInstance.h"
#include "TestDirectory.h"
#include <iostream>

int main()
{
    try
    {
        const std::filesystem::path application = DatabasePaths::ApplicationRoot();
        if (!application.is_absolute() || application.filename() != L"database" ||
            application.parent_path().filename() != L"AtomDL")
            return 1;
        const TestDirectory directory(L"paths");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        EsentInstance engine;
        engine.Start(paths);
        engine.Stop();
        if (std::filesystem::is_empty(paths.logs) || std::filesystem::is_empty(paths.system))
            return 1;
        std::wcout << L"application_root=" << application.wstring() << L'\n';
        std::wcout << L"database_path=" << paths.database.wstring() << L'\n';
        std::cout << "log_files=" << std::distance(std::filesystem::directory_iterator(paths.logs),
                                                   std::filesystem::directory_iterator{})
                  << " system_files=" << std::distance(std::filesystem::directory_iterator(paths.system),
                                                        std::filesystem::directory_iterator{}) << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
