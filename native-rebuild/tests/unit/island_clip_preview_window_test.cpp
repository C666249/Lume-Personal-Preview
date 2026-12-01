#include "platform/windows/dynamic_island/island_clip_preview.h"
#include "platform/windows/dynamic_island/island_tools_data.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace lume::platform::windows;
namespace {
void Check(bool pass, const char* why) { if (!pass) throw std::runtime_error(why); }
void Pump(unsigned ms) {
    const auto end = GetTickCount64() + ms;
    do {
        MSG m{}; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(10);
    } while (GetTickCount64() < end);
}
HWND Popup() {
    HWND found = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM data)->BOOL {
        wchar_t name[128]{}; GetClassNameW(window, name, 128);
        if (std::wcscmp(name, L"LumeIslandClipboardPreview") == 0) { *reinterpret_cast<HWND*>(data) = window; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
}
int main(int argc, char**) {
    Check(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "COM init");
    const auto foreground = GetForegroundWindow();
    MONITORINFO screen{sizeof(screen)}; Check(GetMonitorInfoW(MonitorFromWindow(foreground, MONITOR_DEFAULTTOPRIMARY), &screen), "monitor");
    const LONG x = screen.rcWork.left + (screen.rcWork.right - screen.rcWork.left) / 2 - 200;
    const LONG y = screen.rcWork.top + 25;
    HWND owner = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"Lume Preview Test",
        WS_POPUP, x, y, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(owner != nullptr, "owner window"); ShowWindow(owner, SW_SHOWNOACTIVATE);
    auto clip = std::make_shared<IslandClip>(); clip->kind = IslandClip::Kind::Image;
    clip->imageWidth = 1000; clip->imageHeight = 600;
    BITMAPINFOHEADER header{}; header.biSize = sizeof(header); header.biWidth = 1000; header.biHeight = -600;
    header.biPlanes = 1; header.biBitCount = 32; header.biCompression = BI_RGB;
    clip->image.resize(sizeof(header) + 1000 * 600 * 4); std::memcpy(clip->image.data(), &header, sizeof(header));
    for (unsigned p = sizeof(header); p < clip->image.size(); p += 4) {
        const unsigned pixel = (p / 4000) % 2 ? 0xff4295dd : 0xfff1b754;
        std::memcpy(clip->image.data() + p, &pixel, 4);
    }
    IslandClipboardPreview preview;
    IslandDisplay display{}; display.material = IslandMaterial::None;
    const RECT row{x+20,y+60,x+380,y+100}; const POINT cursor{x+100,y+80};
    preview.Track(owner, clip, row, display, false, cursor);
    Check(Popup() == nullptr, "hover delay before popup"); Pump(300);
    for (int i = 0; i < 30; ++i) { preview.Track(owner, clip, row, display, false, cursor); Pump(20); }
    auto popup = Popup(); Check(popup && IsWindowVisible(popup), "image hover popup visible");
    RECT rect{}; GetWindowRect(popup, &rect);
    Check(rect.right-rect.left > 200 && rect.bottom-rect.top > 150, "useful image preview size");
    Check(rect.left >= screen.rcWork.left && rect.top >= screen.rcWork.top && rect.right <= screen.rcWork.right && rect.bottom <= screen.rcWork.bottom, "popup stays inside work area");
    Check(GetForegroundWindow() == foreground, "preview does not steal focus");
    if (argc > 1) { for (int i=0;i<900;++i) { preview.Track(owner,clip,row,display,false,cursor); Pump(20); } }
    auto text = std::make_shared<IslandClip>(); text->text = L"First line\nSecond line\nhttps://example.test/full/path";
    preview.Track(owner,text,row,display,false,cursor); Pump(300);
    preview.Track(owner,text,row,display,false,cursor); preview.Scroll(-WHEEL_DELTA); Pump(30);
    Check(Popup() && preview.Active(), "switch to stored text");
    preview.Close(); Check(!Popup() && !preview.Active(), "close releases popup");
    DestroyWindow(owner); CoUninitialize();
    std::cout << "Clipboard hover window regressions passed\n";
}
