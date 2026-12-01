#include "platform/windows/dynamic_island/island_window.h"
#include "platform/windows/dynamic_island/island_tools_data.h"
#include <objbase.h>
#include <gdiplus.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>
#include "island_fixture_frame.h"
using namespace lume;
using namespace lume::platform::windows;
namespace {
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int Px(HWND w,float x){return static_cast<int>(std::lround(x*GetDpiForWindow(w)*1.2f/96.f));}
void Click(HWND w,float x,float y){const auto p=MAKELPARAM(Px(w,x),Px(w,y));SendMessageW(w,WM_LBUTTONDOWN,0,p);SendMessageW(w,WM_LBUTTONUP,0,p);}
void Scenario(){
    Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM init");
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;Gdiplus::GdiplusStartup(&token,&input,nullptr);
    {
        std::vector<dock::Entry> apps;for(int i=0;i<24;++i)apps.push_back({"fixture-app-"+std::to_string(i),"App "+std::to_string(i)});
        apps[0].collection=true;apps[0].collectionId="group";apps[0].name="My Apps";
        const auto icon=std::make_shared<const WidgetBitmap>(WidgetBitmap{2,2,{0xff3284df,0xff3284df,0xff3284df,0xff3284df}});
        std::string opened;unsigned rootReads=0;
        IslandApplicationSource source;
        source.entries=[&](const std::string& group){if(group.empty()){++rootReads;return apps;}return std::vector<dock::Entry>{{"member","Member"}};};
        source.icon=[&](const dock::Entry&){return icon;};
        source.open=[&](const dock::Entry& entry){opened=entry.path;return true;};
        IslandWindow island(GetModuleHandleW(nullptr),{});
        island.SetApplicationSource(source);
        auto tools=std::make_shared<IslandToolsData>();tools->ApplyPreferences(true,true,20);island.SetToolsData(tools);
        IslandDisplay display;display.autoHide=false;display.topmost=true;display.hideFullscreen=false;
        auto prefs=widget::Preferences{};prefs.enabled=true;
        Check(island.Start(prefs,display),"start island");island.Expand(true);island.Settle();
        const auto foreground=GetForegroundWindow();
        Click(island.Handle(),110,14);island.Settle();
        Check(island.Page()==IslandPage::Applications&&island.Expanded()&&rootReads>0,"fourth navigation item opens the application page");
        Check(opened.empty()&&GetForegroundWindow()==foreground,"opening the app page does not activate an application");
        RECT bounds{};GetClientRect(island.Handle(),&bounds);
        Check(bounds.right>Px(island.Handle(),400)&&bounds.bottom>Px(island.Handle(),250),"application page is a regular large rectangular panel");
        SaveIslandFixtureFrame(island,L"applications.png");
        Click(island.Handle(),55,100);island.Settle();
        Check(opened.empty(),"a collection opens inside the panel without launching a program");
        Click(island.Handle(),55,100);island.Settle();
        Check(opened=="member"&&!island.Expanded(),"member click launches through host and closes the panel");
        island.Expand(true);island.Settle();Click(island.Handle(),110,14);island.Settle();Click(island.Handle(),30,46);island.Settle();
        Check(island.Page()==IslandPage::Applications,"collection back remains on the fourth page");
        opened.clear();Click(island.Handle(),470,310);island.Settle();
        Click(island.Handle(),55,100);island.Settle();
        Check(!opened.empty()&&opened!="member"&&opened!="fixture-app-0","next page reaches apps beyond the first grid");
        island.Stop();
    }
    Gdiplus::GdiplusShutdown(token);CoUninitialize();
}
}
int main(){
    const auto name=L"LumeApplications-"+std::to_wstring(GetCurrentProcessId());
    const auto desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if(!desktop)return 1;bool passed=false;
    std::thread worker([&]{try{Check(SetThreadDesktop(desktop)!=FALSE,"private desktop");Scenario();passed=true;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';}});
    worker.join();CloseDesktop(desktop);if(passed)std::cout<<"PASS: fourth-page grid, collection, paging and host launch\n";return passed?0:1;
}
