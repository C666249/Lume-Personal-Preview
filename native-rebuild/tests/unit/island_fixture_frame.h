#pragma once
#include "platform/windows/dynamic_island/island_window.h"
#include <gdiplus.h>
#include <filesystem>
inline void SaveIslandFixtureFrame(const lume::platform::windows::IslandWindow& island,const wchar_t* name){
    wchar_t path[32768]{};if(!GetEnvironmentVariableW(L"LUME_ISLAND_V3_FRAMES",path,32768))return;
    const auto frame=island.Frame();RECT bounds{};GetClientRect(island.Handle(),&bounds);
    if(frame.pixels.empty()||bounds.right<=0||bounds.bottom<=0)return;
    std::filesystem::create_directories(path);
    Gdiplus::Bitmap image(bounds.right,bounds.bottom,static_cast<INT>(frame.width*4),PixelFormat32bppPARGB,
        reinterpret_cast<BYTE*>(const_cast<std::uint32_t*>(frame.pixels.data())));
    const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    image.Save((std::filesystem::path(path)/name).c_str(),&png,nullptr);
}
