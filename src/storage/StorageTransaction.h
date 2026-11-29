#pragma once
#include <windows.h>
#include <esent.h>

namespace storage
{
class StorageTransaction final
{
public:
    explicit StorageTransaction(JET_SESID session);
    ~StorageTransaction();
    StorageTransaction(const StorageTransaction&) = delete;
    StorageTransaction& operator=(const StorageTransaction&) = delete;

    void Commit();
    void Rollback();

private:
    JET_SESID session;
    bool active = true;
};
}
