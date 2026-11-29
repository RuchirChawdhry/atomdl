#include "EsentDatabase.h"
#include "TestDirectory.h"
#include <chrono>
#include <iostream>

int main()
{
    try
    {
        const TestDirectory directory(L"database");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        {
            EsentDatabase database(paths);
            if (!database.Created())
                return 1;
            database.Close();
        }
        const std::chrono::steady_clock::time_point created = std::chrono::steady_clock::now();
        const std::uintmax_t bytes = std::filesystem::file_size(paths.database);
        {
            EsentDatabase database(paths);
            if (database.Created())
                return 1;
            database.Close();
        }
        const std::chrono::steady_clock::time_point reopened = std::chrono::steady_clock::now();
        std::cout << "create_and_close_ms=" << std::chrono::duration<double, std::milli>(created - start).count()
                  << " reopen_and_close_ms=" << std::chrono::duration<double, std::milli>(reopened - created).count()
                  << " database_bytes=" << bytes << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
