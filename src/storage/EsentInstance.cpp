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

void EsentInstance::Start(const DatabasePaths& paths)
{
    const std::wstring logs = paths.logs.wstring() + L"\\";
    const std::wstring system = paths.system.wstring() + L"\\";
    const std::filesystem::path temp = paths.system / L"temp.edb";
    CheckJet(JetSetSystemParameterW(&instance, 0, JET_paramLogFilePath, 0, logs.c_str()), "JET_paramLogFilePath");
    CheckJet(JetSetSystemParameterW(&instance, 0, JET_paramSystemPath, 0, system.c_str()), "JET_paramSystemPath");
    CheckJet(JetSetSystemParameterW(&instance, 0, JET_paramTempPath, 0, temp.c_str()), "JET_paramTempPath");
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
