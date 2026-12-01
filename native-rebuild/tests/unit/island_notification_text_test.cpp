#include "platform/windows/dynamic_island/island_window.h"
#include <objbase.h>
#include <gdiplus.h>
#include <iostream>
#include <stdexcept>
#include <thread>
#include "island_fixture_frame.h"
using namespace lume;
using namespace lume::platform::windows;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void Scenario(){
    Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM init");
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
    Check(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"drawing init");
    {
        for(const auto size:{IslandSize::Small,IslandSize::Standard,IslandSize::Large}){
            IslandWindow island(GetModuleHandleW(nullptr),{},[]{return true;});
            IslandDisplay display;display.size=size;display.topmost=true;display.autoHide=false;display.hideFullscreen=false;
            auto prefs=widget::Preferences{};prefs.enabled=true;
            Check(island.Start(prefs,display),"island starts");
            Check(island.ShowNotification({"line-one",L"x 群",L"[1条] 行",{},"wechat"}),"single-line notice accepted");
            island.Settle();const auto expected=island.Frame();island.ClearNotifications();island.Settle();
            Check(island.ShowNotification({"line-breaks",L"x\r\n群",L"[1条]\r\n行",{},"wechat"}),"multiline preview accepted");
            island.Settle();const auto actual=island.Frame();
            Check(expected.width==actual.width&&expected.height==actual.height&&expected.pixels==actual.pixels,
                "WeChat line breaks render identically to spaces in the compact notification");
            if(size==IslandSize::Standard)SaveIslandFixtureFrame(island,L"notification.png");
            island.Stop();
        }
    }
    Gdiplus::GdiplusShutdown(token);CoUninitialize();
}
}
int main(){
    const auto name=L"LumeNotificationText-"+std::to_wstring(GetCurrentProcessId());
    const auto desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if(!desktop){std::cerr<<"private desktop unavailable\n";return 1;}
    bool passed=false;
    std::thread worker([&]{try{Check(SetThreadDesktop(desktop)!=FALSE,"private desktop binding");Scenario();passed=true;}
        catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';}});
    worker.join();CloseDesktop(desktop);
    if(passed)std::cout<<"PASS: compact WeChat previews preserve complete single-line text at all island sizes\n";
    return passed?0:1;
}
