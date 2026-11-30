#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include "Transfer.h"
#include "BitsManager.h"
#include "BitsJob.h"
#include "WindowProperties.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include <deque>
#include <algorithm>
#include <cstring>

namespace
{
HWND window, list, summary, output, run, all, refresh, copy, save;
HFONT font;
HANDLE child=nullptr;
std::filesystem::path executableDir, logPath;
std::deque<unsigned> queue;
std::wstring history;
unsigned active=0;
constexpr int Run=101, All=102, Refresh=103, Copy=104, Save=105;
const wchar_t* names[]={
    L"1 KiB JSON",L"100 HTML pages",L"Changing REST responses",L"Authentication",
    L"Webpage resources",L"1,000 thumbnails",L"AVI timestamp seeking",L"Remote ZIP directory",
    L"Changing RSS",L"Upload and reply",L"Multi-process scheduling",L"Process persistence",
    L"CPU, memory and throughput",L"Fetch API",L"100 GiB remote ranges",L"Parallel segments",
    L"Interrupted response",L"Network cost policy",L"Foreground contention",L"10,000 resources",
    L"Connection reuse",L"HTTP protocol selection",L"Chunked response",L"Conditional GET",
    L"Mixed file sizes",L"Mixed engines",L"Bandwidth cap"};
std::wstring Quote(const std::filesystem::path& path){return L"\""+path.wstring()+L"\"";}
std::wstring Widen(const std::string& bytes)
{
    if(bytes.empty())return {};
    const int length=MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),nullptr,0);
    std::wstring result(length,L'\0');
    MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),result.data(),length);
    return result;
}
std::string Utf8(const std::wstring& value)
{
    if(value.empty())return {};
    const int length=WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    std::string result(length,'\0');
    WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),result.data(),length,nullptr,nullptr);
    return result;
}
std::wstring Json()
{
    std::wstring result=L"{\"format\":\"atomdl-experiment-log-v1\",\"log\":\"";
    for(wchar_t c:history)
    {
        switch(c)
        {
        case L'\\':result+=L"\\\\";break;
        case L'"':result+=L"\\\"";break;
        case L'\r':result+=L"\\r";break;
        case L'\n':result+=L"\\n";break;
        case L'\t':result+=L"\\t";break;
        default:if(c>=32)result+=c;break;
        }
    }
    return result+L"\"}";
}
void SetHistory()
{
    SetWindowTextW(output,history.c_str());
    SendMessageW(output,EM_SETSEL,static_cast<WPARAM>(-1),static_cast<LPARAM>(-1));
    SendMessageW(output,EM_SCROLLCARET,0,0);
}
void State(unsigned i,const wchar_t* state)
{
    LVITEMW item{};item.iSubItem=2;item.pszText=const_cast<wchar_t*>(state);
    SendMessageW(list,LVM_SETITEMTEXTW,i,reinterpret_cast<LPARAM>(&item));
}
void RefreshState()
{
    std::wostringstream text;
    text<<L"Capabilities: BITS persistent jobs / completed-file delivery; WinHTTP incremental streaming / segmented ranges / cap.\r\n";
    bool found=false;
    for(const auto& c:atoms::Discover())if(c.role==L"AtomDL.MainFrame")
    {
        found=true;
        text<<L"AtomDL PID "<<c.process<<L" | visible catalog: BITS active "
            <<atoms::Read(c.window,L"AtomDL.BitsActive").value_or(0)<<L", WinHTTP active "
            <<atoms::Read(c.window,L"AtomDL.WinHttpActive").value_or(0)<<L"\r\n";
    }
    if(!found)text<<L"No live AtomDL frame discovered (or global atom access unavailable).\r\n";
    try
    {
        bits::Manager manager;
        const auto jobs=bits::Job::Enumerate(manager);
        text<<L"Current user's native BITS jobs: "<<jobs.size()<<L"\r\n";
        for(const auto& job:jobs)
        {
            const auto m=job.Inspect();
            text<<L"  "<<job.Name()<<L" | state "<<m.state<<L" | "<<m.progress.BytesTransferred<<L" bytes\r\n";
        }
    }
    catch(const std::exception& error){text<<L"BITS introspection: "<<Widen(error.what())<<L"\r\n";}
    SetWindowTextW(summary,text.str().c_str());
}
std::wstring Id(unsigned i)
{
    if(i==26)return L"throttle";
    return (i<9?L"E0":L"E")+std::to_wstring(i+1);
}
void StartNext()
{
    if(queue.empty())
    {
        EnableWindow(run,TRUE);EnableWindow(all,TRUE);
        RefreshState();return;
    }
    active=queue.front();queue.pop_front();
    const auto id=Id(active);
    std::filesystem::path exe=executableDir/L"transferExperiments.exe";
    std::wstring args=id;
    if(active==6){exe=executableDir/L"transferVideo.exe";args.clear();}
    if(active==10){exe=executableDir/L"transferProcesses.exe";args.clear();}
    if(active==11){exe=executableDir/L"bitsIntegration.exe";args=Quote(executableDir/L"AtomDL.exe")+L" winhttp";}
    if(active>=14){exe=executableDir/L"transferAdvanced.exe";}
    history+=L"\r\n=== "+id+L" "+names[active]+L" ===\r\n";
    SetHistory();
    State(active,L"Running");
    if(!std::filesystem::is_regular_file(exe))
    {
        history+=L"Executable missing: "+exe.wstring()+L"\r\n";SetHistory();State(active,L"Unavailable");StartNext();return;
    }
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
    HANDLE file=CreateFileW(logPath.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,nullptr);
    STARTUPINFOW start{};start.cb=sizeof(start);start.dwFlags=STARTF_USESTDHANDLES;
    start.hStdOutput=file;start.hStdError=file;start.hStdInput=input;
    PROCESS_INFORMATION process{};
    std::wstring command=Quote(exe)+L" "+args;
    const BOOL created=file!=INVALID_HANDLE_VALUE && input!=INVALID_HANDLE_VALUE &&
        CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&process);
    if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
    if(!created){history+=L"Failed to launch workload.\r\n";SetHistory();State(active,L"Failed");StartNext();return;}
    CloseHandle(process.hThread);child=process.hProcess;
}
void Finished()
{
    DWORD code=1;GetExitCodeProcess(child,&code);CloseHandle(child);child=nullptr;
    std::ifstream file(logPath,std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(file)),{});
    const std::wstring raw=Widen(bytes);
    for(wchar_t c:raw){if(c==L'\n' && (history.empty() || history.back()!=L'\r'))history+=L'\r';history+=c;}
    history+=L"\r\nExit code: "+std::to_wstring(code)+L"\r\n";
    State(active,code==0?L"Completed":L"Failed");SetHistory();StartNext();
}
void CopyJson()
{
    const std::wstring json=Json();
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,(json.size()+1)*sizeof(wchar_t));
    if(!memory)return;
    void* target=GlobalLock(memory);
    if(!target){GlobalFree(memory);return;}
    memcpy(target,json.c_str(),(json.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);
    if(!OpenClipboard(window)){GlobalFree(memory);return;}
    EmptyClipboard();
    if(!SetClipboardData(CF_UNICODETEXT,memory))GlobalFree(memory);
    CloseClipboard();
}
void Export()
{
    wchar_t path[MAX_PATH]=L"atomdl-experiments.json";
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=window;
    dialog.lpstrFilter=L"JSON files\0*.json\0All files\0*.*\0";dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;
    dialog.lpstrDefExt=L"json";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
    if(GetSaveFileNameW(&dialog)){std::ofstream file(std::filesystem::path(path),std::ios::binary);file<<Utf8(Json());}
}
LRESULT CALLBACK Proc(HWND hwnd,UINT message,WPARAM w,LPARAM l)
{
    switch(message)
    {
    case WM_CREATE:
    {
        window=hwnd;
        const HINSTANCE instance=GetModuleHandleW(nullptr);
        font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        auto control=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id){
            HWND h=CreateWindowW(cls,label,WS_CHILD|WS_VISIBLE|style,0,0,0,0,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
            SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);return h;
        };
        refresh=control(L"BUTTON",L"Refresh live",WS_TABSTOP,Refresh);
        run=control(L"BUTTON",L"Run selected",WS_TABSTOP,Run);
        all=control(L"BUTTON",L"Run all",WS_TABSTOP,All);
        copy=control(L"BUTTON",L"Copy JSON",WS_TABSTOP,Copy);
        save=control(L"BUTTON",L"Export JSON",WS_TABSTOP,Save);
        summary=control(L"EDIT",L"",WS_BORDER|ES_MULTILINE|ES_READONLY|WS_VSCROLL,0);
        list=control(WC_LISTVIEWW,L"",WS_BORDER|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP,0);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        const wchar_t* cols[]={L"ID",L"Experiment",L"Status"};
        const int widths[]={55,205,100};
        for(int i=0;i<3;++i){LVCOLUMNW col{};col.mask=LVCF_TEXT|LVCF_WIDTH;col.pszText=const_cast<wchar_t*>(cols[i]);col.cx=widths[i];ListView_InsertColumn(list,i,&col);}
        for(unsigned i=0;i<_countof(names);++i)
        {
            std::wstring id=Id(i);LVITEMW item{};item.mask=LVIF_TEXT;item.iItem=i;item.pszText=id.data();ListView_InsertItem(list,&item);
            ListView_SetItemText(list,i,1,const_cast<wchar_t*>(names[i]));State(i,L"Not run");
        }
        output=control(L"EDIT",L"",WS_BORDER|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_HSCROLL|ES_AUTOHSCROLL,0);
        SendMessageW(output,EM_SETLIMITTEXT,0x7fffffff,0);
        history=L"Run an experiment to collect actual results. No measurements loaded.";
        SetHistory();RefreshState();return 0;
    }
    case WM_SIZE:
    {
        int width=LOWORD(l),height=HIWORD(l);
        HWND buttons[]={refresh,run,all,copy,save};for(int i=0;i<5;++i)MoveWindow(buttons[i],8+i*120,8,112,28,TRUE);
        MoveWindow(summary,8,44,(std::max)(0,width-16),105,TRUE);
        MoveWindow(list,8,157,365,(std::max)(0,height-165),TRUE);
        MoveWindow(output,381,157,(std::max)(0,width-389),(std::max)(0,height-165),TRUE);return 0;
    }
    case WM_COMMAND:
        if(LOWORD(w)==Refresh)RefreshState();
        if(LOWORD(w)==Copy)CopyJson();
        if(LOWORD(w)==Save)Export();
        if(!child && (LOWORD(w)==Run || LOWORD(w)==All))
        {
            if(LOWORD(w)==All)for(unsigned i=0;i<_countof(names);++i)queue.push_back(i);
            else{const int selected=ListView_GetNextItem(list,-1,LVNI_SELECTED);if(selected<0)return 0;queue.push_back(static_cast<unsigned>(selected));}
            EnableWindow(run,FALSE);EnableWindow(all,FALSE);StartNext();
        }
        return 0;
    case WM_CLOSE:
        if(child){MessageBoxW(hwnd,L"An experiment is running. Close after it finishes.",L"Transfer Engine Inspector",MB_OK);return 0;}
        DestroyWindow(hwnd);return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    default:return DefWindowProcW(hwnd,message,w,l);
    }
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show)
{
    wchar_t path[MAX_PATH]{},temp[MAX_PATH]{},log[MAX_PATH]{};
    GetModuleFileNameW(nullptr,path,MAX_PATH);executableDir=std::filesystem::path(path).parent_path();
    if(!GetTempPathW(MAX_PATH,temp)||!GetTempFileNameW(temp,L"adl",0,log))return 1;
    logPath=log;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&controls);
    WNDCLASSW type{};type.lpfnWndProc=Proc;type.hInstance=instance;type.lpszClassName=L"AtomDL.TransferInspector";
    type.hCursor=LoadCursorW(nullptr,IDC_ARROW);type.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
    if(!RegisterClassW(&type))return 1;
    HWND hwnd=CreateWindowW(type.lpszClassName,L"Transfer Engine Inspector",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1000,650,nullptr,nullptr,instance,nullptr);
    if(!hwnd)return 1;
    ShowWindow(hwnd,show);
    bool done=false;
    while(!done)
    {
        const DWORD count=child?1:0;
        const DWORD wait=MsgWaitForMultipleObjectsEx(count,child?&child:nullptr,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if(count && wait==WAIT_OBJECT_0)Finished();
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
        {
            if(message.message==WM_QUIT){done=true;break;}
            TranslateMessage(&message);DispatchMessageW(&message);
        }
    }
    DeleteFileW(logPath.c_str());return 0;
}
