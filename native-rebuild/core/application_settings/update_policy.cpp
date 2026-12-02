#include "core/application_settings/application_settings.h"
#include "core/application_settings/json_codec.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <utility>
namespace lume::application_settings {
namespace {
std::optional<std::array<std::uint32_t, 4>> Version(std::string_view text) {
    if (text.empty() || text.size() > 43) return {};
    std::array<std::uint32_t, 4> parts{};
    unsigned count = 0;
    std::size_t start = 0;
    while (start < text.size()) {
        if (count == 4) return {};
        const auto end = text.find('.', start);
        const auto piece = text.substr(start, end == text.npos ? text.size() - start : end - start);
        if (piece.empty() || !std::all_of(piece.begin(), piece.end(), [](char c) { return c >= '0' && c <= '9'; })) return {};
        const auto result = std::from_chars(piece.data(), piece.data() + piece.size(), parts[count++]);
        if (result.ec != std::errc{} || result.ptr != piece.data() + piece.size()) return {};
        if (end == text.npos) break;
        start = end + 1;
        if (start == text.size()) return {};
    }
    if (count < 2) return {};
    return parts;
}
std::optional<std::pair<std::string,std::string>> PersonalTag(std::string_view tag){
    if(tag.empty()||tag.front()!='v')return {};
    const auto marker=tag.find("-preview.");if(marker==tag.npos)return {};
    const auto base=tag.substr(1,marker-1),revision=tag.substr(marker+9);
    if(std::count(base.begin(),base.end(),'.')!=2||!Version(base)||revision.empty()||revision.size()>5||revision.front()=='0')return {};
    unsigned build=0;const auto result=std::from_chars(revision.data(),revision.data()+revision.size(),build);
    if(result.ec!=std::errc{}||result.ptr!=revision.data()+revision.size()||!build||build>65535)return {};
    return std::pair{std::string(base)+"."+std::to_string(build),"Lume-Preview-V"+std::to_string(build)+"-Setup-x64.exe"};
}
bool PersonalUrl(std::string_view url){
    constexpr std::string_view prefix="https://github.com/C666249/Lume-Personal-Preview/releases/download/";
    if(url.substr(0,prefix.size())!=prefix)return false;
    const auto rest=url.substr(prefix.size());const auto slash=rest.find('/');if(slash==rest.npos)return false;
    const auto release=PersonalTag(rest.substr(0,slash));return release&&rest.substr(slash+1)==release->second;
}
}
std::optional<int> CompareVersions(std::string_view left, std::string_view right) noexcept {
    const auto a = Version(left), b = Version(right);
    if (!a || !b) return {};
    return *a == *b ? 0 : *a < *b ? -1 : 1;
}
bool IsOfficialUpdateUrl(std::string_view url) noexcept {
    constexpr std::string_view prefix = "https://";
    if (url.size() > 4096 || url.substr(0, prefix.size()) != prefix) return false;
    for (const unsigned char c : url) if (c <= 32 || c >= 127 || c == '\\' || c == '#') return false;
    if(PersonalUrl(url))return true;
    const auto end = url.find('/', prefix.size());
    if (end == url.npos) return false;
    const auto host = url.substr(prefix.size(), end - prefix.size());
    return host == "lumedesktop.com" || host == "www.lumedesktop.com" || host == "static.lumedesktop.com";
}
bool IsUpdateRedirectUrl(std::string_view url) noexcept {
    if(url.size()>8192||url.substr(0,8)!="https://")return false;
    for(const unsigned char c:url)if(c<=32||c>=127||c=='\\'||c=='#')return false;
    const auto end=url.find('/',8);if(end==url.npos)return false;
    const auto host=url.substr(8,end-8);
    if(host!="release-assets.githubusercontent.com"&&host!="objects.githubusercontent.com")return false;
    const auto path=url.substr(end,url.find('?',end)==url.npos?url.size()-end:url.find('?',end)-end);
    constexpr std::string_view prefix="/github-production-release-asset";
    return path.substr(0,prefix.size())==prefix&&path.size()>prefix.size()&&
        (path[prefix.size()]=='/'||path[prefix.size()]=='-')&&path.find("..") ==path.npos&&path.find('%')==path.npos;
}
ManifestResult EvaluateGitHubRelease(std::string_view body,std::string_view current) noexcept {
    try{
        const auto json=detail::ParseObject(body);
        if(!json.contains("draft")||!json["draft"].is_boolean()||json["draft"]!=false||
           !json.contains("prerelease")||!json["prerelease"].is_boolean()||json["prerelease"]!=false)return {{"error",{},0},"update-incompatible"};
        const auto tag=json.at("tag_name").get<std::string>();const auto release=PersonalTag(tag);
        if(!release)return {{"error",{},0},"update-version"};
        const auto comparison=CompareVersions(release->first,current);if(!comparison)return {{"error",{},0},"update-version"};
        if(*comparison<=0)return {{"current",release->first,0},{}};
        const auto& assets=json.at("assets");if(!assets.is_array()||assets.size()>64)return {{"error",{},0},"update-manifest"};
        const nlohmann::json* selected=nullptr;
        for(const auto& asset:assets)if(asset.is_object()&&asset.value("name",std::string{})==release->second){if(selected)return {{"error",{},0},"update-manifest"};selected=&asset;}
        if(!selected||selected->value("state",std::string{})!="uploaded")return {{"error",{},0},"update-incompatible"};
        const auto url=selected->at("browser_download_url").get<std::string>();
        if(url!="https://github.com/C666249/Lume-Personal-Preview/releases/download/"+tag+"/"+release->second)return {{"error",{},0},"update-manifest"};
        const auto digest=selected->at("digest").get<std::string>();if(digest.size()!=71||digest.substr(0,7)!="sha256:")return {{"error",{},0},"update-manifest"};
        const nlohmann::json manifest{{"version",release->first},{"runtime",NativeRuntime},{"channel",NativeChannel},
            {"downloadUrl",url},{"sha256",digest.substr(7)},{"size",selected->at("size")}};
        return EvaluateManifest(manifest.dump(),current);
    }catch(...){return {{"error",{},0},"update-manifest"};}
}
ManifestResult EvaluateManifest(std::string_view body, std::string_view current) noexcept {
    try {
        const auto json = detail::ParseObject(body);
        if(json.contains("tag_name"))return EvaluateGitHubRelease(body,current);
        const auto version = json.at("version").get<std::string>();
        const auto comparison = CompareVersions(version, current);
        if (!comparison) return {{"error", {}, 0}, "update-version"};
        if (*comparison <= 0) return {{"current", version, 0}, {}};
        if (!json.contains("runtime") || !json["runtime"].is_string() || json["runtime"] != NativeRuntime ||
            !json.contains("channel") || !json["channel"].is_string() || json["channel"] != NativeChannel)
            return {{"incompatible", version, 0}, "update-incompatible"};
        const auto url = json.at("downloadUrl").get<std::string>();
        const auto checksum = json.at("sha256").get<std::string>();
        const auto pathname = url.substr(0, url.find('?'));
        if (!IsOfficialUpdateUrl(url) || pathname.size() < 4 || pathname.substr(pathname.size() - 4) != ".exe" ||
            checksum.size() != 64 || !std::all_of(checksum.begin(), checksum.end(), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            })) return {{"error", version, 0}, "update-manifest"};
        if (!json.contains("size") || !json["size"].is_number_integer() || json["size"] < 2 ||
            json["size"] > 1073741824) return {{"error", version, 0}, "update-manifest"};
        return {{"available", version, 0}, {}, {url, checksum, json["size"].get<std::uint64_t>()}};
    } catch (...) { return {{"error", {}, 0}, "update-manifest"}; }
}
}
