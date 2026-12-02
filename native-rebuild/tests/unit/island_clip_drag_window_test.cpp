#include "platform/windows/dynamic_island/island_window.h"
#include "platform/windows/dynamic_island/island_clip_drag.h"
#include <objbase.h>
#include <gdiplus.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace lume;
using namespace lume::platform::windows;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
int Px(HWND window,float value){return static_cast<int>(std::lround(value*GetDpiForWindow(window)*1.2f/96.f));}
LPARAM Point(HWND window,float x,float y){return MAKELPARAM(Px(window,x),Px(window,y));}
void Pump(DWORD duration){const auto until=GetTickCount64()+duration;while(GetTickCount64()<until){MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}Sleep(1);}}
void Click(HWND window,float x,float y){const auto point=Point(window,x,y);SendMessageW(window,WM_LBUTTONDOWN,0,point);SendMessageW(window,WM_LBUTTONUP,0,point);}
std::wstring Clipboard(HWND owner){Check(OpenClipboard(owner)!=FALSE,"open isolated clipboard");const auto data=GetClipboardData(CF_UNICODETEXT);
    auto* text=static_cast<const wchar_t*>(data?GlobalLock(data):nullptr);std::wstring value=text?text:L"";
    if(text)GlobalUnlock(data);CloseClipboard();return value;}
void Scenario(){
    Check(SUCCEEDED(OleInitialize(nullptr)),"OLE init");Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
    Check(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"graphics init");
    {
        auto tools=std::make_shared<IslandToolsData>();tools->ApplyPreferences(true,true,20);
        for(int i=0;i<6;++i){IslandClip clip;clip.text=L"fixture item "+std::to_wstring(i);tools->Remember(std::move(clip));}
        unsigned exports=0;std::uint64_t exported=0;
        tools->dragClipboard=[&](HWND,std::shared_ptr<const IslandClip> clip){++exports;exported=clip->id;};
        IslandWindow island(GetModuleHandleW(nullptr),{});island.SetToolsData(tools);
        IslandDisplay display;display.autoHide=false;display.topmost=true;display.hideFullscreen=false;
        widget::Preferences prefs;prefs.enabled=true;Check(island.Start(prefs,display),"start island");
        island.Expand(true);island.Settle();const auto window=island.Handle();Click(window,54,14);island.Settle();
        Check(island.Page()==IslandPage::Clipboard,"open clipboard page");
        IslandClip sentinel;sentinel.text=L"unchanged clipboard";Check(WriteIslandClipboard(window,sentinel),"seed isolated clipboard");
        tools->selfCopySequence=GetClipboardSequenceNumber();island.Settle();
        const auto first=tools->history.front()->id;
        SendMessageW(window,WM_LBUTTONDOWN,0,Point(window,70,45));Sleep(420);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,Point(window,82,45));
        SendMessageW(window,WM_LBUTTONUP,0,Point(window,82,45));
        Check(exports==1&&exported==first,"long press exports the selected immutable entry exactly once");
        Check(tools->history.front()->id==first&&Clipboard(window)==sentinel.text,"export gesture neither reorders nor copies on release");
        island.Settle();const auto beforeReorder=tools->history.front()->id;
        SendMessageW(window,WM_LBUTTONDOWN,0,Point(window,70,45));
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,Point(window,70,96));
        SendMessageW(window,WM_LBUTTONUP,0,Point(window,70,96));island.Settle();Pump(350);
        Check(exports==1&&tools->history.front()->id!=beforeReorder,"ordinary quick dragging still reorders without exporting");
        const auto clicked=tools->history.front()->text;Click(window,70,45);
        Check(Clipboard(window)==clicked,"single click still copies the visible item");
        island.Expand(true);island.Settle();Click(window,54,14);island.Settle();
        SendMessageW(window,WM_LBUTTONDOWN,0,Point(window,70,45));Sleep(420);ReleaseCapture();
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,Point(window,82,45));SendMessageW(window,WM_LBUTTONUP,0,Point(window,82,45));
        Check(exports==1,"capture loss cancels an armed long press");
        SendMessageW(window,WM_LBUTTONDOWN,0,Point(window,70,45));
        IslandClip newer;newer.text=L"arriving item";tools->Remember(std::move(newer));island.RefreshTools();Sleep(420);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,Point(window,82,45));SendMessageW(window,WM_LBUTTONUP,0,Point(window,82,45));
        Check(exports==1,"history refresh cannot export a replacement row");
        island.Stop();
    }
    Gdiplus::GdiplusShutdown(token);OleUninitialize();
}
}
int main(){
    const auto station=CreateWindowStationW(nullptr,0,WINSTA_ALL_ACCESS,nullptr);if(!station)return 1;
    USEROBJECTFLAGS flags{};DWORD needed=0;
    if(!GetUserObjectInformationW(station,UOI_FLAGS,&flags,sizeof(flags),&needed)||(flags.dwFlags&WSF_VISIBLE))return 1;
    const auto original=GetProcessWindowStation();if(!SetProcessWindowStation(station)){CloseWindowStation(station);return 1;}
    const auto desktop=CreateDesktopW(L"LumeClipboardDragFixture",nullptr,nullptr,0,GENERIC_ALL,nullptr);bool passed=false;
    if(desktop){std::thread worker([&]{try{Check(SetThreadDesktop(desktop)!=FALSE,"private desktop");
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);Scenario();passed=true;}
        catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';}});worker.join();CloseDesktop(desktop);}
    SetProcessWindowStation(original);CloseWindowStation(station);
    if(passed)std::cout<<"PASS: native long press, click, reorder and cancellation\n";return passed?0:1;
}
