#pragma once
#include <cwctype>
#include <string>
#include <string_view>
namespace lume::platform::windows {
// Notification sources may put the unread count and summary on separate lines.
// Only the compact presentation is flattened; stored/detail text stays intact.
inline std::wstring CompactNotificationText(std::wstring_view text) {
    std::wstring result;result.reserve(text.size());bool space=false;
    for(const auto c:text){
        if(std::iswspace(c)||c==0x85||c==0x2028||c==0x2029){space=!result.empty();continue;}
        if(space){result+=L' ';space=false;}
        result+=c;
    }
    return result;
}
}
