#include "BitsTest.h"
#include <bits5_0.h>

void Scenario(bits::Manager& manager, HttpServer& server, const TestDirectory& directory,
              const wchar_t* url, const wchar_t* file, bool dynamic, bool required)
{
    TestJob test(manager, server.Url(url), directory.path / file);
    if (dynamic)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJob5> extended;
        bits::Check(test.job.Native()->QueryInterface(IID_PPV_ARGS(extended.GetAddressOf())), "Job5");
        BITS_JOB_PROPERTY_VALUE value{};
        value.Enable = TRUE;
        bits::Check(extended->SetProperty(BITS_JOB_PROPERTY_DYNAMIC_CONTENT, value), "Dynamic content");
    }
    test.job.Resume();
    const bool transferred = WaitTransferred(test.job, 10000);
    const auto metadata = test.job.Inspect();
    std::wcout << L"scenario=" << url << L" dynamic=" << dynamic << L" transferred=" << transferred
        << L" state=" << metadata.state << L" error=" << metadata.error << L'\n';
    if (transferred)
    {
        test.job.Complete();
        Verify(test.path, server.Payload());
    }
    if (required) Require(transferred, "Required HTTP compatibility case");
    if (std::wstring_view(url) == L"/missing")
        Require(!transferred && metadata.state == BG_JOB_STATE_ERROR, "404 is a native error");
}
int main()
{
    try
    {
        HttpServer server;
        const TestDirectory directory(L"bits-compat");
        bits::Manager manager;
        Scenario(manager, server, directory, L"/redirect", L"redirect.bin", false, true);
        Scenario(manager, server, directory, L"/no-range", L"no-range.bin", false, false);
        Scenario(manager, server, directory, L"/dynamic", L"unknown.bin", false, false);
        Scenario(manager, server, directory, L"/dynamic", L"dynamic.bin", true, true);
        Scenario(manager, server, directory, L"/missing", L"missing.bin", false, false);
        std::cout << "bits_http_compatibility=passed\n";
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
