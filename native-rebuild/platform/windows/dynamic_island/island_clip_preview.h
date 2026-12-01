#pragma once

#include "platform/windows/dynamic_island/island_window.h"

namespace lume::platform::windows {
struct IslandClip;

class IslandClipboardPreview final {
public:
    IslandClipboardPreview();
    ~IslandClipboardPreview();
    IslandClipboardPreview(const IslandClipboardPreview&) = delete;
    IslandClipboardPreview& operator=(const IslandClipboardPreview&) = delete;

    void Track(HWND owner, std::shared_ptr<const IslandClip> hovered, RECT row,
               const IslandDisplay&, bool english, POINT cursor);
    bool Active() const;
    bool Contains(POINT) const;
    void Scroll(int delta);
    void Close();
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
