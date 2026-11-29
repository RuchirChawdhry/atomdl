#include <windows.h>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

int main()
{
    constexpr std::uint32_t count = 10000;
    const std::wstring name = LR"(\\.\mailslot\AtomDL\Burst-)" +
        std::to_wstring(GetCurrentProcessId());
    HANDLE receiver = CreateMailslotW(name.c_str(), sizeof(std::uint32_t), 2000, nullptr);
    if (receiver == INVALID_HANDLE_VALUE)
    {
        std::cerr << "CreateMailslotW: " << GetLastError() << '\n';
        return 1;
    }

    HANDLE sender = CreateFileW(name.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (sender == INVALID_HANDLE_VALUE)
    {
        std::cerr << "CreateFileW: " << GetLastError() << '\n';
        CloseHandle(receiver);
        return 1;
    }

    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (event == nullptr)
    {
        std::cerr << "CreateEventW: " << GetLastError() << '\n';
        CloseHandle(sender);
        CloseHandle(receiver);
        return 1;
    }

    std::uint32_t sent = 0;
    DWORD writeError = ERROR_SUCCESS;
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::thread writer([&]()
    {
        for (std::uint32_t sequence = 0; sequence < count; ++sequence)
        {
            DWORD bytes = 0;
            if (!WriteFile(sender, &sequence, sizeof(sequence), &bytes, nullptr))
            {
                writeError = GetLastError();
                break;
            }
            if (bytes != sizeof(sequence))
            {
                writeError = ERROR_WRITE_FAULT;
                break;
            }
            ++sent;
        }
    });

    // Sequence values are measurement data, not acknowledgement IDs.
    std::vector<bool> seen(count, false);
    std::uint32_t received = 0;
    std::uint32_t unique = 0;
    std::uint32_t outOfOrder = 0;
    std::uint32_t malformed = 0;
    DWORD readError = ERROR_SUCCESS;
    while (received < count)
    {
        std::uint32_t sequence = 0;
        DWORD bytes = 0;
        OVERLAPPED operation{};
        operation.hEvent = event;
        ResetEvent(event);
        if (!ReadFile(receiver, &sequence, sizeof(sequence), &bytes, &operation))
        {
            DWORD error = GetLastError();
            if (error != ERROR_IO_PENDING)
            {
                readError = error;
                break;
            }
            if (!GetOverlappedResult(receiver, &operation, &bytes, TRUE))
            {
                readError = GetLastError();
                break;
            }
        }

        if (bytes != sizeof(sequence) || sequence >= count)
            ++malformed;
        else
        {
            if (!seen[sequence])
            {
                seen[sequence] = true;
                ++unique;
            }
            if (sequence != received)
                ++outOfOrder;
        }
        ++received;
    }
    writer.join();
    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();

    CloseHandle(event);
    CloseHandle(sender);
    CloseHandle(receiver);

    std::cout << "attempted=" << count
              << " sent=" << sent
              << " received=" << received
              << " missing=" << count - unique
              << " malformed=" << malformed
              << " out_of_order=" << outOfOrder
              << " write_error=" << writeError
              << " read_error=" << readError
              << " elapsed_seconds=" << elapsed
              << " messages_per_second=" << received / elapsed << '\n';

    return sent == count && unique == count && malformed == 0 &&
        outOfOrder == 0 && writeError == ERROR_SUCCESS &&
        readError == ERROR_SUCCESS ? 0 : 1;
}
