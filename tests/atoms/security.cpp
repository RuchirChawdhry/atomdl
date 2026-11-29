#include "Atom.h"
#include <iostream>
#include <vector>
int main()
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    std::cout << "session=" << session << '\n';
    wchar_t station[256]{};
    DWORD bytes = 0;
    if (GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), &bytes))
        std::wcout << L"window_station=" << station << L'\n';
    BOOL inJob = FALSE;
    IsProcessInJob(GetCurrentProcess(), nullptr, &inJob);
    JOBOBJECT_BASIC_UI_RESTRICTIONS restrictions{};
    const BOOL queried = QueryInformationJobObject(nullptr, JobObjectBasicUIRestrictions,
        &restrictions, sizeof(restrictions), nullptr);
    std::cout << "in_job=" << inJob << " job_ui_query=" << queried
        << " ui_restrictions=" << restrictions.UIRestrictionsClass
        << " global_atoms_restricted=" << ((restrictions.UIRestrictionsClass & JOB_OBJECT_UILIMIT_GLOBALATOMS) != 0) << '\n';
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    {
        DWORD length = 0;
        GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &length);
        std::vector<BYTE> buffer(length);
        if (GetTokenInformation(token, TokenIntegrityLevel, buffer.data(), length, &length))
        {
            const auto* label = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(buffer.data());
            const DWORD count = *GetSidSubAuthorityCount(label->Label.Sid);
            std::cout << "integrity_rid=" << *GetSidSubAuthority(label->Label.Sid, count - 1) << '\n';
        }
        CloseHandle(token);
    }
    for (const wchar_t* prefix : {L"AtomDL.AccessProbe.", L"AtomDL.Experiment.", L"AtomDL.Cross.", L"AtomDL.Perf."})
    {
        const std::wstring name = std::wstring(prefix) + std::to_wstring(GetCurrentProcessId());
        const ATOM atom = GlobalAddAtomW(name.c_str());
        const DWORD error = atom ? 0 : GetLastError();
        std::wcout << L"prefix=" << prefix << L" atom=" << atom << L" error=" << error << L'\n';
        if (atom) GlobalDeleteAtom(atom);
    }
    std::cout << "global_access_error=" << atoms::GlobalAccessError() << '\n';
    // A single hosted session cannot prove cross-session or cross-integrity behavior.
    return 0;
}
