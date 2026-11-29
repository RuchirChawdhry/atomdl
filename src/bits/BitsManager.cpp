#include "BitsManager.h"

namespace bits
{
Manager::Manager()
{
    Check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx");
    try
    {
        Check(CoCreateInstance(__uuidof(BackgroundCopyManager), nullptr, CLSCTX_LOCAL_SERVER,
                               IID_PPV_ARGS(manager.GetAddressOf())), "Create BITS manager");
    }
    catch (...)
    {
        CoUninitialize();
        throw;
    }
}

Manager::~Manager()
{
    manager.Reset();
    CoUninitialize();
}
}
