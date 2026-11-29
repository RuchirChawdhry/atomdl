#pragma once
#include <filesystem>

struct DatabasePaths
{
    std::filesystem::path root;
    std::filesystem::path database;
    std::filesystem::path logs;
    std::filesystem::path system;

    static std::filesystem::path ApplicationRoot();
    static DatabasePaths Create(const std::filesystem::path& root);
};
