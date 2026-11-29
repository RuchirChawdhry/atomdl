#pragma once
#include <windows.h>
#include <esent.h>
#include <string>
#include <vector>
#include <stdexcept>

struct Parameter
{
    unsigned long id;
    const char* name;
    JET_API_PTR value;
};

struct Profile
{
    std::vector<Parameter> parameters;
    int updates = 1000;
    int batch = 1;
    bool lazy = false;
    bool mixed = false;
    bool recovery = false;
};

#define PARAM(name, value) Parameter{JET_param##name, #name, static_cast<JET_API_PTR>(value)}

inline Profile Configuration(const std::string& name)
{
    Profile profile;
    if (name == "default")
        return profile;
    if (name == "legacy" || name == "small")
    {
        profile.parameters = {PARAM(Configuration, name == "small" ? 0 : 1)};
        profile.recovery = true;
        return profile;
    }
    if (name.starts_with("cache-"))
    {
        const JET_API_PTR mib = std::stoul(name.substr(6));
        JET_API_PTR pageSize = 0;
        if (JetGetSystemParameterW(0, 0, JET_paramDatabasePageSize, &pageSize, nullptr, 0) < 0 || pageSize == 0)
            throw std::runtime_error("Cannot determine database page size");
        profile.parameters = {PARAM(EnableAdvanced, 1), PARAM(CacheSizeMin, 16),
            PARAM(CacheSizeMax, mib * 1048576 / pageSize)};
        return profile;
    }
    if (name.starts_with("filecache-"))
    {
        const int mode = std::stoi(name.substr(10));
        profile.parameters = {PARAM(EnableAdvanced, 1), PARAM(EnableFileCache, mode != 0),
                              PARAM(EnableViewCache, mode == 2)};
        return profile;
    }
    if (name.starts_with("page-"))
    {
        profile.parameters = {PARAM(EnableAdvanced, 1),
                              PARAM(DatabasePageSize, std::stoul(name.substr(5)) * 1024)};
        return profile;
    }
    if (name == "circular-off" || name == "circular-on")
    {
        profile.parameters = {PARAM(EnableAdvanced, 1), PARAM(CircularLog, name == "circular-on")};
        profile.updates = 1000000;
        profile.batch = 1000;
        profile.recovery = true;
        return profile;
    }
    if (name.starts_with("commit-"))
    {
        profile.recovery = true;
        const std::string mode = name.substr(7);
        if (mode == "lazy")
            profile.lazy = true;
        else if (mode == "mixed")
        {
            profile.batch = 100;
            profile.mixed = true;
        }
        else
            profile.batch = std::stoi(mode);
        return profile;
    }
    if (name.starts_with("logsize-") || name.starts_with("logbuffers-") ||
        name.starts_with("logasync-"))
    {
        profile.parameters = {PARAM(EnableAdvanced, 1)};
        if (name.starts_with("logsize-"))
            profile.parameters.push_back(PARAM(LogFileSize, std::stoul(name.substr(8))));
        else if (name.starts_with("logbuffers-"))
            profile.parameters.push_back(PARAM(LogBuffers, std::stoul(name.substr(11))));
        else
            profile.parameters.push_back(PARAM(LogFileCreateAsynch, name == "logasync-1"));
        return profile;
    }
    if (name.starts_with("checkpoint-"))
    {
        profile.parameters = {PARAM(EnableAdvanced, 1),
                              PARAM(CheckpointDepthMax, std::stoul(name.substr(11)) * 1024)};
        profile.recovery = true;
        return profile;
    }
    if (name == "minimal")
    {
        profile.parameters = {PARAM(EnableAdvanced, 1), PARAM(MaxSessions, 4),
            PARAM(MaxOpenTables, 32), PARAM(MaxCursors, 64), PARAM(MaxTemporaryTables, 0)};
        profile.recovery = true;
        return profile;
    }
    throw std::runtime_error("Unknown configuration: " + name);
}
