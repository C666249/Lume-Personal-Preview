#include "platform/windows/dynamic_island/wechat_preview.h"
#include "platform/windows/dynamic_island/notification_receiver.h"
#include <objbase.h>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <cwchar>
using namespace lume::platform::windows;
namespace {
void Check(bool pass, const char* why) { if (!pass) throw std::runtime_error(why); }
template<class Predicate> void Eventually(Predicate predicate) {
    const auto end = GetTickCount64() + 8000;
    while (!predicate()) { Check(GetTickCount64() < end, "fixture timed out"); Sleep(50); }
}
HWND WindowFor(DWORD pid, const wchar_t* title = nullptr) {
    struct Find { DWORD pid; const wchar_t* title; HWND window = nullptr; } find{pid, title};
    EnumWindows([](HWND window, LPARAM data)->BOOL {
        auto& f = *reinterpret_cast<Find*>(data); DWORD pid = 0; GetWindowThreadProcessId(window, &pid);
        wchar_t text[256]{}; GetWindowTextW(window, text, 256);
        if (pid == f.pid && (!f.title || std::wcscmp(f.title, text) == 0)) { f.window = window; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&find));
    return find.window;
}
struct Fixture {
    PROCESS_INFORMATION process{}; HWND window = nullptr;
    ~Fixture() {
        if (window) PostMessageW(window, 0x8002, 0, 0);
        if (process.hProcess) {
            if (WaitForSingleObject(process.hProcess, 2000) == WAIT_TIMEOUT) TerminateProcess(process.hProcess, 1);
            CloseHandle(process.hProcess); CloseHandle(process.hThread);
        }
    }
};
}
int Run(int argc, wchar_t** argv) {
    Check(argc == 2, "fixture path required");
    Check(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "COM init");
    Fixture fixture;
    std::wstring command = L"\"" + std::wstring(argv[1]) + L"\"";
    STARTUPINFOW start{sizeof(start)};
    Check(CreateProcessW(argv[1], command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &fixture.process) != FALSE, "start fixture");
    Eventually([&] { fixture.window = WindowFor(fixture.process.dwProcessId, L"Lume WeChat Preview Fixture"); return fixture.window; });
    std::cout << "fixture window ready\n" << std::flush;
    Eventually([&] { return ReadWeChatSessionPreviews(fixture.window).size() == 1; });
    std::cout << "session list readable\n" << std::flush;
    const auto initial = ReadWeChatSessionPreviews(fixture.window);
    Check(initial[0].title == L"Test Chat" && initial[0].body == L"baseline", "read only session summary");
    std::size_t backgroundCount = 0;
    std::thread reader([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        backgroundCount = ReadWeChatSessionPreviews(fixture.window).size();
        CoUninitialize();
    });
    reader.join(); Check(backgroundCount == 1, "background UI Automation reads fixture");
    IslandNotificationReceiver receiver;
    receiver.Configure({true, false, true, true, fixture.process.dwProcessId});
    Eventually([&] { return receiver.Snapshot().wechat == "listening"; });
    std::cout << "receiver listening\n" << std::flush;
    try { Eventually([&] { return receiver.Snapshot().wechatPreviewAvailable; }); }
    catch (...) { std::cerr << "baseline status: " << receiver.Snapshot().wechatPreviewStatus << '\n'; throw; }
    std::cout << "receiver baseline ready\n" << std::flush;
    Check(receiver.Drain().empty(), "no old messages replayed");
    HWND hook = nullptr;
    for (HWND candidate = nullptr; (candidate = FindWindowExW(nullptr, candidate, L"LumeIslandNotificationReceiver", nullptr));) {
        DWORD pid = 0; GetWindowThreadProcessId(candidate, &pid);
        if (pid == GetCurrentProcessId()) { hook = candidate; break; }
    }
    Check(hook != nullptr, "receiver hook created");
    const auto flash = [&] {
        DWORD_PTR result{};
        Check(SendMessageTimeoutW(hook, RegisterWindowMessageW(L"SHELLHOOK"), HSHELL_FLASH,
            reinterpret_cast<LPARAM>(fixture.window), SMTO_ABORTIFHUNG, 1000, &result) != 0, "attention signal");
    };
    SendMessageW(fixture.window, 0x8001, 1, 0); flash();
    std::vector<ReceivedIslandNotification> notices;
    Eventually([&] { notices = receiver.Drain(); return !notices.empty(); });
    std::cout << "first delivery count=" << notices.size() << " source=" << notices[0].source << " id=" << notices[0].id
        << " title-length=" << notices[0].title.size() << " body-length=" << notices[0].body.size() << '\n' << std::flush;
    const auto updated = ReadWeChatSessionPreviews(fixture.window);
    Check(updated.size() == 1 && updated[0].body == L"incoming screenshot [图片]", "fixture publishes expected Unicode summary");
    Check(notices.size() == 1 && notices[0].source == "wechat" && notices[0].title == L"Test Chat" &&
        notices[0].body == L"incoming screenshot [图片]", "chat and content delivered");
    flash(); Sleep(600); Check(receiver.Drain().empty(), "duplicate flash ignored");
    SendMessageW(fixture.window, 0x8001, 2, 0); flash();
    Eventually([&] { notices = receiver.Drain(); return !notices.empty(); });
    Check(notices.size() == 1 && notices[0].body == L"second incoming message", "second message within 30 seconds delivered");
    receiver.Configure({}); Check(receiver.Drain().empty(), "disable clears queued content");
    receiver.Shutdown(); CoUninitialize();
    std::cout << "WeChat native accessibility and receiver integration passed\n";
    return 0;
}
int wmain(int argc, wchar_t** argv) {
    try { return Run(argc, argv); }
    catch (const std::exception& error) { std::cerr << "FAIL: " << error.what() << '\n'; return 1; }
}
