#include "StorageTransaction.h"
#include "EsentError.h"

namespace storage
{
StorageTransaction::StorageTransaction(JET_SESID session) : session(session)
{
    CheckJet(JetBeginTransaction(session), "JetBeginTransaction");
}

StorageTransaction::~StorageTransaction()
{
    if (active)
        JetRollback(session, 0);
}

void StorageTransaction::Commit()
{
    CheckJet(JetCommitTransaction(session, 0), "JetCommitTransaction");
    active = false;
}

void StorageTransaction::Rollback()
{
    CheckJet(JetRollback(session, 0), "JetRollback");
    active = false;
}
}
