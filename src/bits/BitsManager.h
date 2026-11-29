#pragma once
#include <windows.h>
#include <bits.h>
#include <wrl/client.h>
#include <stdexcept>
#include <string>

namespace bits
{
inline void Check(HRESULT result, const char* operation)
{
    if (FAILED(result))
        throw std::runtime_error(std::string(operation) + ": HRESULT " + std::to_string(result));
}

class Manager final
{
public:
    Manager();
    ~Manager();
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;
    IBackgroundCopyManager* Native() const { return manager.Get(); }
private:
    Microsoft::WRL::ComPtr<IBackgroundCopyManager> manager;
};
}
