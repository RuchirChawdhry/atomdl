#include "HttpServer.h"
#include <winhttp.h>
#include <iostream>
int main()
{
    try
    {
        HttpServer server(65536);
        HINTERNET session = WinHttpOpen(L"AtomDL fixture test", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
        URL_COMPONENTS url{sizeof(url)};
        url.dwHostNameLength = static_cast<DWORD>(-1);
        const std::wstring address = server.Url();
        if (!WinHttpCrackUrl(address.c_str(), 0, 0, &url))
            return 1;
        HINTERNET connection = WinHttpConnect(session, L"127.0.0.1", url.nPort, 0);
        HINTERNET request = WinHttpOpenRequest(connection, L"GET", L"/payload.bin", nullptr, nullptr, nullptr, 0);
        if (!WinHttpSendRequest(request, L"Range: bytes=10-19", static_cast<DWORD>(-1), nullptr, 0, 0, 0) ||
            !WinHttpReceiveResponse(request, nullptr))
            return 1;
        char bytes[10]{};
        DWORD received = 0;
        if (!WinHttpReadData(request, bytes, sizeof(bytes), &received) || received != sizeof(bytes) ||
            !std::equal(bytes, bytes + 10, server.Payload().begin() + 10))
            return 1;
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        std::cout << "range_fixture=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
