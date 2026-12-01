#include "platform/windows/dynamic_island/wechat_preview.h"
#include "platform/windows/dynamic_island/notification_receiver.h"
#include <iostream>
#include <stdexcept>
using namespace lume::platform::windows;
void Check(bool pass) { if (!pass) throw std::runtime_error("WeChat preview regression"); }
int main() {
    Check(IsWeChatNotificationSource(L"WeChat"));
    Check(IsWeChatNotificationSource(L"Weixin"));
    Check(IsWeChatNotificationSource(L"Tencent.WeChat"));
    for (const auto* id : {L"", L"NotWeChat", L"WeChatFake", L"QQ", L"Tencent.QQMusic", L"WeChat.exe"})
        Check(!IsWeChatNotificationSource(id));
    auto item = ParseWeChatSessionPreview(L"session_item_小明", L"小明 已置顶 明天见 16:30");
    Check(item && item->title == L"小明" && item->body == L"明天见");
    item = ParseWeChatSessionPreview(L"session_item_项目群", L"项目群 [3条] 小李: [图片] 09:01");
    Check(item && item->title == L"项目群" && item->body == L"[3条] 小李: [图片]");
    item = ParseWeChatSessionPreview(L"session_item_A B", L"A B hello\nworld 11/28");
    Check(item && item->title == L"A B" && item->body == L"hello\nworld");
    Check(!ParseWeChatSessionPreview(L"chat_message_list", L"history"));
    Check(!ParseWeChatSessionPreview(L"session_item_小明", L"some other text"));
    Check(!ParseWeChatSessionPreview(L"session_item_小明", L"小明 16:30"));
    WeChatPreviewTracker tracker;
    auto a = *ParseWeChatSessionPreview(L"session_item_小明", L"小明 old 16:30");
    Check(tracker.Update({a}, true).empty()); // Never replay initial history.
    auto b = a; b.body = L"new message";
    Check(tracker.Update({b}, false).empty()); // A UI change alone is not incoming.
    b.body = L"second message";
    auto notices = tracker.Update({b}, true);
    Check(notices.size() == 1 && notices[0].title == b.title && notices[0].body == b.body);
    Check(tracker.Update({b}, true).empty()); // Repeated flashes do not duplicate.
    Check(tracker.Update({}, true).empty()); // Minimized/unavailable list preserves baseline.
    Check(tracker.Update({b}, true).empty());
    b.body = L"third message";
    Check(tracker.Update({b}, true).size() == 1); // No 30-second content throttle.
    tracker.Reset();
    Check(tracker.Update({b}, true).empty()); // Re-enable establishes a new baseline.
    std::cout << "WeChat preview regressions passed\n";
}
