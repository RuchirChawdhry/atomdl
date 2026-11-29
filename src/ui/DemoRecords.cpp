#include "DemoRecords.h"

std::vector<DownloadRecord> DemoRecords()
{
    return {
        {{L"windows-sdk.iso", L"2.4 GB", L"0 B", L"0%", L"--", L"--", L"Queued",
          L"2026-11-29 10:00", L"https://example.com/windows-sdk.iso"},
         {2400000000ULL, 0, 0, 0, 0}, Category::Queued},
        {{L"archive.zip", L"128 MB", L"128 MB", L"100%", L"--", L"--", L"Completed",
          L"2026-11-29 10:01", L"https://example.com/archive.zip"},
         {128000000ULL, 128000000ULL, 100, 0, 0}, Category::Completed},
        {{L"setup.exe", L"64 MB", L"0 B", L"0%", L"--", L"--", L"Queued",
          L"2026-11-29 10:02", L"https://example.com/setup.exe"},
         {64000000ULL, 0, 0, 0, 0}, Category::Queued},
        {{L"documentation.pdf", L"12 MB", L"12 MB", L"100%", L"--", L"--", L"Completed",
          L"2026-11-29 10:03", L"https://example.com/documentation.pdf"},
         {12000000ULL, 12000000ULL, 100, 0, 0}, Category::Completed},
        {{L"tools.zip", L"32 MB", L"8 MB", L"25%", L"--", L"--", L"Paused",
          L"2026-11-29 10:04", L"https://example.com/tools.zip"},
         {32000000ULL, 8000000ULL, 25, 0, 0}, Category::Paused},
        {{L"image.iso", L"800 MB", L"0 B", L"0%", L"--", L"--", L"Failed",
          L"2026-11-29 10:05", L"https://example.com/image.iso"},
         {800000000ULL, 0, 0, 0, 0}, Category::Failed},
        {{L"sample.bin", L"4 MB", L"0 B", L"0%", L"--", L"--", L"Cancelled",
          L"2026-11-29 10:06", L"https://example.com/sample.bin"},
         {4000000ULL, 0, 0, 0, 0}, Category::Cancelled}
    };
}
