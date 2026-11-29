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
    throw std::runtime_error("Unknown configuration: " + name);
}
