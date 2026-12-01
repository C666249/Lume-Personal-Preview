#include "platform/windows/dynamic_island/wechat_preview.h"
#include <objbase.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <cwctype>
#include <regex>

namespace lume::platform::windows {
namespace {
using Microsoft::WRL::ComPtr;
std::wstring Trim(std::wstring value) {
    const auto space = [](wchar_t c) { return std::iswspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), space));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), space).base(), value.end());
    return value;
}
std::wstring Name(IUIAutomationElement* element, bool id) {
    BSTR value = nullptr;
    const auto hr = id ? element->get_CurrentAutomationId(&value) : element->get_CurrentName(&value);
    std::wstring result;
    if (SUCCEEDED(hr) && value) result.assign(value, std::min<UINT>(SysStringLen(value), 4096));
    SysFreeString(value);
    return result;
}
}
std::optional<WeChatConversationPreview> ParseWeChatSessionPreview(std::wstring_view id, std::wstring_view name) {
    constexpr std::wstring_view prefix = L"session_item_";
    if (id.substr(0, prefix.size()) != prefix || id.size() <= prefix.size() || id.size() > 512 || name.size() > 4096) return {};
    std::wstring title(id.substr(prefix.size()));
    if (name.substr(0, title.size()) != title || name.size() <= title.size() || !std::iswspace(name[title.size()])) return {};
    auto body = Trim(std::wstring(name.substr(title.size())));
    for (const std::wstring marker : {L"已置顶", L"Pinned"}) {
        if (body.compare(0, marker.size(), marker) == 0 &&
            (body.size() == marker.size() || std::iswspace(body[marker.size()]))) body = Trim(body.substr(marker.size()));
    }
    // The accessibility name appends a time/date after the actual summary.
    static const std::wregex time(LR"(\s+(?:[0-2]?[0-9]:[0-5][0-9]|[0-9]{1,2}/[0-9]{1,2}|昨天|前天|Yesterday|星期[一二三四五六日天]|周[一二三四五六日天])$)");
    body = Trim(std::regex_replace(body, time, L""));
    if (body.empty() || std::regex_match(body, std::wregex(LR"([0-2]?[0-9]:[0-5][0-9])"))) return {};
    if (body.size() > 1000) body.resize(1000);
    return WeChatConversationPreview{std::wstring(id), std::move(title), std::move(body)};
}
std::vector<WeChatConversationPreview> ReadWeChatSessionPreviews(HWND window, std::string* status) {
    std::vector<WeChatConversationPreview> result;
    const auto stage = [&](const char* value) { if (status) *status = value; };
    stage("automation-unavailable");
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)))) return result;
    ComPtr<IUIAutomation2> bounded;
    if (SUCCEEDED(automation.As(&bounded))) { bounded->put_ConnectionTimeout(200); bounded->put_TransactionTimeout(200); }
    ComPtr<IUIAutomationElement> root, list;
    stage("window-unavailable");
    if (FAILED(automation->ElementFromHandle(window, &root)) || !root) return result;
    VARIANT id{}; id.vt = VT_BSTR; id.bstrVal = SysAllocString(L"session_list");
    ComPtr<IUIAutomationCondition> condition;
    const auto hr = automation->CreatePropertyCondition(UIA_AutomationIdPropertyId, id, &condition);
    VariantClear(&id);
    stage("session-list-unavailable");
    if (FAILED(hr) || FAILED(root->FindFirst(TreeScope_Descendants, condition.Get(), &list)) || !list) return result;
    ComPtr<IUIAutomationCondition> all;
    ComPtr<IUIAutomationElementArray> items;
    stage("session-items-unavailable");
    if (FAILED(automation->CreateTrueCondition(&all)) || FAILED(list->FindAll(TreeScope_Children, all.Get(), &items)) || !items) return result;
    int length = 0;
    if (FAILED(items->get_Length(&length))) return result;
    for (int i = 0; i < std::min(length, 64); ++i) {
        ComPtr<IUIAutomationElement> item;
        if (FAILED(items->GetElement(i, &item)) || !item) continue;
        if (auto preview = ParseWeChatSessionPreview(Name(item.Get(), true), Name(item.Get(), false))) result.push_back(std::move(*preview));
    }
    stage(result.empty() ? "no-summaries" : "available");
    return result;
}
std::vector<WeChatConversationPreview> WeChatPreviewTracker::Update(const std::vector<WeChatConversationPreview>& items, bool recentAttention) {
    std::vector<WeChatConversationPreview> changed;
    if (items.empty()) return changed;
    for (const auto& item : items) {
        const auto previous = summaries_.find(item.key);
        if (initialized_ && recentAttention && (previous == summaries_.end() || previous->second != item.body)) changed.push_back(item);
        summaries_[item.key] = item.body;
    }
    initialized_ = true;
    if (summaries_.size() > 256) {
        summaries_.clear();
        for (const auto& item : items) summaries_[item.key] = item.body;
    }
    return changed;
}
void WeChatPreviewTracker::Reset() { initialized_ = false; summaries_.clear(); }
}
