#pragma once
#include <windows.h>
#include <esent.h>
#include <stdexcept>
#include <string>

inline void CheckJet(JET_ERR result, const char* operation)
{
    if (result < JET_errSuccess)
        throw std::runtime_error(std::string(operation) + ": JET_ERR " + std::to_string(result));
}
