#pragma once
#include <windows.h>
#include <esent.h>
#include <cstdint>

enum class DownloadStatus : std::uint8_t
{
    Queued = 1, Downloading, Paused, Completed, Failed, Cancelled
};

void EnsureSchema(JET_SESID session, JET_DBID database);
