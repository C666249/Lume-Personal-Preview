// Isolated desktop and in-memory settings: never touches the installed Dock.
#include "apps/shell/dock_session.h"
#include "platform/windows/dock/dock_sources.h"
#include "platform/windows/diagnostics/runtime_log.h"
#include "vendor/nlohmann/json.hpp"
#include <objbase.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

namespace {
void Check(bool value, const char* why) {
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
struct Files final : lume::settings::IFileStore {
    std::map<std::string,std::string> data;
    bool Read(const std::string& p,std::string& v) const override {auto i=data.find(p);if(i==data.end())return false;v=i->second;return true;}
    bool Exists(const std::string& p) const override {return data.count(p)!=0;}
    bool Write(const std::string& p,const std::string& v) override {data[p]=v;return true;}
    bool Rename(const std::string& a,const std::string& b) override {if(!data.count(a))return false;data[b]=data[a];data.erase(a);return true;}
    bool Remove(const std::string& p) override {data.erase(p);return true;}
};
template<class Predicate> bool Await(Predicate predicate,DWORD ms=4500) {
    auto end=GetTickCount64()+ms;
    do {MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}if(predicate())return true;Sleep(5);}while(GetTickCount64()<end);
    return predicate();
}
void Scenario() {
    using namespace lume;
    using shell::DockSession;
    using platform::windows::DisplayMonitor;
    Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"initialize isolated COM");
    Files files;
    dock::Preferences p;p.enabled=true;p.transparent=true;p.controlCenter=false;p.launchpadEnabled=false;
    Check(dock::Encode(p,files.data["dock.json"]),"encode fixture preferences");
    const auto original=files.data;
    bool displaysReady=false;
    shell::DockSessionOptions o;o.preferencesPath="dock.json";o.verification=true;
    o.monitors=[&]{return displaysReady?platform::windows::ConnectedDisplayMonitors():std::vector<DisplayMonitor>{};};
    {
        DockSession session(GetModuleHandleW(nullptr),o,{}, {},{},[]{return false;},&files);
        Check(!session.Restore(),"first restore reports transient failure");
        Check(session.Snapshot().enabled&&!session.Running(),"failure preserves enabled intent");
        displaysReady=true;
        Check(Await([&]{return session.Running();}),"Dock recovers without a settings click once display appears");
        Check(nlohmann::json::parse(session.State()).value("error",std::string{}).empty(),"recovery clears runtime error");
        Check(files.data==original,"recovery does not rewrite preferences");
        session.Shutdown();
    }
    displaysReady=false;
    {
        DockSession session(GetModuleHandleW(nullptr),o,{}, {},{},[]{return false;},&files);
        Check(!session.Restore(),"second transient failure");
        session.HandlePage(ui::PageCommand::DockDisable);
        displaysReady=true;
        Await([]{return false;},1400);
        Check(!session.Running()&&!session.Snapshot().enabled,"explicit disable cancels pending recovery");
        session.Shutdown();
    }
    Check(dock::Encode(p,files.data["dock.json"]),"restore fixture preferences");
    displaysReady=false;
    {
        DockSession session(GetModuleHandleW(nullptr),o,{}, {},{},[]{return false;},&files);
        Check(!session.Restore(),"shutdown fixture initially fails");
        session.Shutdown();displaysReady=true;
        Await([]{return false;},1400);
        Check(!session.Running(),"shutdown cancels pending recovery");
    }
    p.animation=true;
    Check(dock::Encode(p,files.data["dock.json"]),"encode animation fixture");
    o.animationScope.directory=L"C:\\LumeMissingHostFixture";
    {
        DockSession session(GetModuleHandleW(nullptr),o,{}, {},{},[]{return false;},&files);
        Check(session.Restore()&&session.Running(),"missing optional animation host must not hide Dock");
        const auto state=nlohmann::json::parse(session.State());
        Check(state.value("error",std::string{})=="animation","animation degradation is observable");
        Check(session.Snapshot().animation,"temporary failure retains animation preference");
        session.Shutdown();
    }
    CoUninitialize();
    std::puts("PASS Dock startup recovery, disable/shutdown cancellation and animation isolation");
}
}
int wmain(int argc,wchar_t**) {
    if(argc>1){Scenario();return 0;}
    const auto name=L"LumeDockStartupTest-"+std::to_wstring(GetCurrentProcessId());
    auto desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    Check(desktop!=nullptr,"create hidden test desktop");
    wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
    auto command=std::wstring(L"\"")+exe+L"\" --scenario";
    auto location=L"WinSta0\\"+name;
    STARTUPINFOW s{};s.cb=sizeof(s);s.lpDesktop=location.data();s.dwFlags=STARTF_USESTDHANDLES;
    s.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);s.hStdError=GetStdHandle(STD_ERROR_HANDLE);s.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION child{};
    auto job=CreateJobObjectW(nullptr,nullptr);Check(job!=nullptr,"create test job");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    Check(SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))!=FALSE,"bound test lifetime");
    Check(CreateProcessW(exe,command.data(),nullptr,nullptr,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&s,&child)!=FALSE,"launch test desktop child");
    Check(AssignProcessToJobObject(job,child.hProcess)!=FALSE,"assign test job");ResumeThread(child.hThread);
    Check(WaitForSingleObject(child.hProcess,20000)==WAIT_OBJECT_0,"test finishes in time");
    DWORD result=1;GetExitCodeProcess(child.hProcess,&result);
    CloseHandle(child.hThread);CloseHandle(child.hProcess);CloseHandle(job);CloseDesktop(desktop);
    return static_cast<int>(result);
}
