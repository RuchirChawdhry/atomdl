#include "EsentDatabase.h"
#include "EsentError.h"
#include "Schema.h"

EsentDatabase::EsentDatabase(const DatabasePaths& paths) : filename(paths.database)
{
    engine.Start(paths);
    CheckJet(JetBeginSessionW(engine.Handle(), &session, nullptr, nullptr), "JetBeginSession");
    created = !std::filesystem::exists(filename);
    if (created)
    {
        CheckJet(JetCreateDatabaseW(session, filename.c_str(), nullptr, &database, 0),
                 "JetCreateDatabase");
    }
    else
    {
        CheckJet(JetAttachDatabaseW(session, filename.c_str(), 0), "JetAttachDatabase");
        CheckJet(JetOpenDatabaseW(session, filename.c_str(), nullptr, &database, 0),
                 "JetOpenDatabase");
    }
    EnsureSchema(session, database);
}

EsentDatabase::~EsentDatabase()
{
    if (database != JET_dbidNil)
        JetCloseDatabase(session, database, 0);
    if (session != JET_sesidNil)
        JetEndSession(session, 0);
}

void EsentDatabase::Close()
{
    CheckJet(JetCloseDatabase(session, database, 0), "JetCloseDatabase");
    database = JET_dbidNil;
    CheckJet(JetDetachDatabaseW(session, filename.c_str()), "JetDetachDatabase");
    CheckJet(JetEndSession(session, 0), "JetEndSession");
    session = JET_sesidNil;
    engine.Stop();
}
