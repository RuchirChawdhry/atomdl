#pragma once
#include "../ipc/TransferProtocol.h"
#include <atomic>
#include <future>
#include <thread>
#include <optional>

namespace transfer
{
class WinHttpWorker final
{
public:
    explicit WinHttpWorker(std::wstring output = ipc::WinHttpEventsSlot());
    ~WinHttpWorker();
    WinHttpWorker(const WinHttpWorker&) = delete;
    WinHttpWorker& operator=(const WinHttpWorker&) = delete;
    void Stop();
private:
    enum class Control { Running, Pause, Cancel, Done };
    void Run(std::promise<void> ready);
    void Download(storage::DownloadRecord record, std::atomic<Control>& control, std::stop_token cancellation);
    void Publish(const storage::DownloadRecord& record);
    std::wstring output;
    std::optional<ipc::DatagramSender> eventSender;
    HANDLE stop = nullptr;
    std::thread thread;
};
}
