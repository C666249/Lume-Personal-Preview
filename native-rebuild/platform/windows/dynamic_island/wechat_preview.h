#pragma once
#include <windows.h>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lume::platform::windows {
struct WeChatConversationPreview {
    std::wstring key, title, body;
};
std::optional<WeChatConversationPreview> ParseWeChatSessionPreview(std::wstring_view id, std::wstring_view name);
// Reads only the session_list, never the selected conversation's message list.
std::vector<WeChatConversationPreview> ReadWeChatSessionPreviews(HWND window, std::string* status = nullptr);
class WeChatPreviewTracker {
public:
    std::vector<WeChatConversationPreview> Update(const std::vector<WeChatConversationPreview>&, bool recentAttention);
    void Reset();
private:
    bool initialized_ = false;
    std::unordered_map<std::wstring, std::wstring> summaries_;
};
}
