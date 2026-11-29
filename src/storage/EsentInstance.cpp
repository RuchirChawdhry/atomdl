#include "EsentInstance.h"
#include "EsentError.h"

EsentInstance::EsentInstance()
{
    CheckJet(JetCreateInstanceW(&instance, L"AtomDL"), "JetCreateInstance");
}

EsentInstance::~EsentInstance()
{
    if (instance != JET_instanceNil)
        JetTerm(instance);
}

void EsentInstance::Start()
{
    const JET_ERR result = JetInit(&instance);
    if (result < JET_errSuccess)
        instance = JET_instanceNil;
    CheckJet(result, "JetInit");
}

void EsentInstance::Stop()
{
    CheckJet(JetTerm(instance), "JetTerm");
    instance = JET_instanceNil;
}
