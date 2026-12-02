#include "platform/windows/dynamic_island/island_clip_drag.h"
#include <objbase.h>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace lume::platform::windows;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Scenario(){
    Check(SUCCEEDED(OleInitialize(nullptr)),"OLE init");
    HWND source=CreateWindowW(L"STATIC",L"source",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
    HWND target=CreateWindowW(L"STATIC",L"editor fixture",WS_POPUP|WS_VISIBLE,100,300,500,150,nullptr,nullptr,nullptr,nullptr);
    HWND edit=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE,10,10,450,90,target,nullptr,nullptr,nullptr);
    Check(source&&target&&edit,"create isolated editor");ShowWindow(target,SW_SHOWNOACTIVATE);ShowWindow(edit,SW_SHOWNOACTIVATE);
    UpdateWindow(target);UpdateWindow(edit);
    RECT rect{};GetWindowRect(edit,&rect);const POINT point{rect.left+20,rect.top+20};
    IslandClip text;text.text=L"拖放粘贴 🌙";unsigned copies=0;
    const auto copy=[&]{++copies;return WriteIslandClipboard(source,text);};
    Check(PasteIslandClipIntoNativeEdit(edit,copy),"ordinary input accepts paste when it has no OLE drop target");
    wchar_t contents[256]{};GetWindowTextW(edit,contents,256);
    Check(text.text==contents&&copies==1,"fallback inserts the selected Unicode content exactly once");
    SendMessageW(edit,EM_SETREADONLY,TRUE,0);copies=0;
    Check(!PasteIslandClipIntoNativeEdit(edit,copy)&&!copies,"read-only input is never copied into or pasted into");
    SendMessageW(edit,EM_SETREADONLY,FALSE,0);SetWindowTextW(edit,L"unchanged");copies=0;
    Check(!PasteIslandClipIntoNativeEdit(edit,[&]{++copies;return false;})&&copies==1,"failed copy cannot trigger paste");
    GetWindowTextW(edit,contents,256);Check(std::wstring(contents)==L"unchanged","copy failure preserves the input");
    Check(!PasteIslandClipAt(nullptr,point,copy),"a closed source cannot paste later");
    DestroyWindow(edit);DestroyWindow(target);DestroyWindow(source);OleUninitialize();
}
}
int main(){
    const auto original=GetProcessWindowStation();const auto station=CreateWindowStationW(nullptr,0,WINSTA_ALL_ACCESS,nullptr);if(!station)return 1;
    USEROBJECTFLAGS flags{};DWORD needed=0;
    if(!GetUserObjectInformationW(station,UOI_FLAGS,&flags,sizeof(flags),&needed)||(flags.dwFlags&WSF_VISIBLE)||!SetProcessWindowStation(station))return 1;
    const auto desktop=CreateDesktopW(L"ClipboardPasteFixture",nullptr,nullptr,0,GENERIC_ALL,nullptr);bool passed=false;
    if(desktop){std::thread worker([&]{try{Check(SetThreadDesktop(desktop)!=FALSE,"private desktop");Scenario();passed=true;}
        catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';}});worker.join();CloseDesktop(desktop);}
    SetProcessWindowStation(original);CloseWindowStation(station);
    if(passed)std::cout<<"PASS: native input fallback, readonly and failed-copy boundaries\n";return passed?0:1;
}
