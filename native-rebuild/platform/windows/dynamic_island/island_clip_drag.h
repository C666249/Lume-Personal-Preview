#pragma once
#include "platform/windows/dynamic_island/island_tools_data.h"
namespace lume::platform::windows {
class IslandClipDragPayload final {
public:
    explicit IslandClipDragPayload(const IslandClip&,std::filesystem::path directory={});
    ~IslandClipDragPayload();
    IDataObject* Data() const noexcept;
    std::filesystem::path ImageFile() const;
    void RetainImage() noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct IslandClipDragResult {bool dropped=false,pasted=false;};
// Called only for an actual release over a writable input. Never presses Enter.
bool PasteIslandClipAt(HWND source,POINT screen,const std::function<bool()>& copy);
// Native control primitive; the caller has already validated the drop location.
bool PasteIslandClipIntoNativeEdit(HWND target,const std::function<bool()>& copy);
IslandClipDragResult DragIslandClipboard(HWND source,const IslandClip&,const std::function<bool()>& copy);
}
