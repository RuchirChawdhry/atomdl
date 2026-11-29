#pragma once
#include "EsentInstance.h"

class EsentDatabase final
{
public:
    explicit EsentDatabase(const DatabasePaths& paths);
    ~EsentDatabase();
    EsentDatabase(const EsentDatabase&) = delete;
    EsentDatabase& operator=(const EsentDatabase&) = delete;

    void Close();
    JET_SESID Session() const { return session; }
    JET_DBID Handle() const { return database; }
    bool Created() const { return created; }

private:
    EsentInstance engine;
    std::filesystem::path filename;
    JET_SESID session = JET_sesidNil;
    JET_DBID database = JET_dbidNil;
    bool created = false;
};
