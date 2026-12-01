#include "platform/windows/dynamic_island/island_clip_preview.h"

#include "platform/windows/dynamic_island/island_tools_data.h"
#include "platform/windows/widget_ui/layered_surface.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace lume::platform::windows {
namespace {
constexpr wchar_t PreviewClass[] = L"LumeIslandClipboardPreview";
constexpr ULONGLONG HoverDelay = 275, TransferDelay = 240;
constexpr float Padding = 16.f, BodyTop = 44.f, TextSize = 13.f, Radius = 19.f;

struct Placement {
    POINT at{};
    LONG width = 0, height = 0;
    int dx = 0, dy = 0;
};

Placement PlacePreview(RECT work, RECT island, RECT row, unsigned dpi, const IslandClip& clip) {
    const float scale = dpi / 96.f;
    const LONG gap = std::max(1L, std::lround(8 * scale));
    InflateRect(&work, -gap, -gap);
    const LONG widths[] = {work.right - island.right - gap, island.left - work.left - gap,
                           work.right - work.left, work.right - work.left};
    const LONG heights[] = {work.bottom - work.top, work.bottom - work.top,
                            work.bottom - island.bottom - gap, island.top - work.top - gap};
    const float desiredWidth = clip.kind == IslandClip::Kind::Image ? 720.f : 370.f;
    int side = -1;
    LONG bestArea = 0;
    for (int i = 0; i < 4; ++i) {
        if (widths[i] < std::lround(174 * scale) || heights[i] < std::lround(96 * scale)) continue;
        const auto area = std::min(widths[i], std::lround(desiredWidth * scale)) *
                          std::min(heights[i], std::lround(560 * scale));
        if (area > bestArea) { side = i; bestArea = area; }
        if (i < 2 && widths[i] >= std::lround((clip.kind == IslandClip::Kind::Image ? 410.f : 320.f) * scale) &&
            heights[i] >= std::lround(220 * scale)) { side = i; break; }
    }
    if (side < 0) return {};

    float width = std::min(desiredWidth, widths[side] / scale);
    float height = std::min(clip.kind == IslandClip::Kind::Image ? 560.f : 340.f, heights[side] / scale);
    if (clip.kind == IslandClip::Kind::Image && clip.imageWidth && clip.imageHeight) {
        const auto fit = std::min({1.f / scale, (width - 2 * Padding) / clip.imageWidth,
                                  (height - BodyTop - Padding) / clip.imageHeight});
        width = std::min(width, std::max(232.f, clip.imageWidth * fit + 2 * Padding));
        height = std::min(height, std::max(105.f, clip.imageHeight * fit + BodyTop + Padding));
    }
    Placement placed;
    placed.width = std::lround(width * scale);
    placed.height = std::lround(height * scale);
    const LONG centeredX = row.left + (row.right - row.left - placed.width) / 2;
    const LONG alignedY = row.top - std::lround(14 * scale);
    placed.at.x = side == 0 ? island.right + gap : side == 1 ? island.left - gap - placed.width :
        std::clamp(centeredX, work.left, work.right - placed.width);
    placed.at.y = side == 2 ? island.bottom + gap : side == 3 ? island.top - gap - placed.height :
        std::clamp(alignedY, work.top, work.bottom - placed.height);
    placed.dx = side == 0 ? -1 : side == 1 ? 1 : 0;
    placed.dy = side == 2 ? -1 : side == 3 ? 1 : 0;
    return placed;
}

struct ImageRequest {
    std::uint64_t generation;
    std::shared_ptr<const IslandClip> clip;
    unsigned width, height;
};
}  // namespace

struct IslandClipboardPreview::State {
    HWND popup = nullptr;
    std::unique_ptr<WidgetCanvas> canvas;
    LayeredSurface surface;
    WidgetMaterialRuntime glass;
    LumeMaterialParameters lastGlass{};
    IslandMaterial material = IslandMaterial::None;
    bool materialReady = false, english = false, animated = false, loading = false;
    bool needsDraw = false, imageSuspended = false;
    unsigned dpi = 96;
    Placement placement;
    std::shared_ptr<const IslandClip> candidate, shown;
    ULONGLONG candidateAt = 0, awayAt = 0, frameAt = 0;
    float opacity = 0, scroll = 0, scrollMax = 0;
    IslandClipImagePreview image;
    struct Block {
        std::wstring text;
        float height = 0;
    };
    std::vector<Block> blocks;

    std::mutex mutex;
    std::condition_variable wake;
    std::optional<ImageRequest> pending;
    std::optional<IslandClipImagePreview> complete;
    std::uint64_t generation = 0;
    bool stopping = false;
    std::thread worker;

    ~State() {
        Hide();
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        if (worker.joinable()) worker.join();
    }

    void Work() {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (;;) {
            ImageRequest request;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [this] { return stopping || pending.has_value(); });
                if (stopping) break;
                request = std::move(*pending);
                pending.reset();
            }
            IslandClipImagePreview decoded;
            try {
                if (SUCCEEDED(com)) decoded = DecodeIslandClipPreview(*request.clip, request.width, request.height);
            } catch (...) {
                // An unavailable or damaged stored image gets the same inline fallback.
            }
            std::lock_guard lock(mutex);
            if (!stopping && request.generation == generation)
                complete = std::move(decoded);
        }
        if (SUCCEEDED(com)) CoUninitialize();
    }

    void CancelImage() {
        std::lock_guard lock(mutex);
        ++generation;
        pending.reset();
        complete.reset();
    }

    void RequestImage() {
        loading = true;
        try {
            if (!worker.joinable()) worker = std::thread([this] { Work(); });
        } catch (...) {
            loading = false;
            return;
        }
        {
            std::lock_guard lock(mutex);
            pending = ImageRequest{generation, shown,
                static_cast<unsigned>(std::max(1L, placement.width - std::lround(2 * Padding * dpi / 96))),
                static_cast<unsigned>(std::max(1L, placement.height - std::lround((BodyTop + Padding) * dpi / 96)))};
        }
        wake.notify_one();
    }

    void ReceiveImage() {
        std::lock_guard lock(mutex);
        if (!complete) return;
        image = std::move(*complete);
        complete.reset();
        loading = false;
        needsDraw = true;
    }

    static LRESULT CALLBACK Procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE) {
            const auto state = reinterpret_cast<const CREATESTRUCTW*>(l)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        }
        auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (message) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_MOUSEWHEEL:
            if (state) state->Scroll(GET_WHEEL_DELTA_WPARAM(w));
            return 0;
        case WM_NCDESTROY:
            if (state && state->popup == hwnd) state->popup = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            break;
        }
        return DefWindowProcW(hwnd, message, w, l);
    }

    bool Create(HWND owner) {
        if (popup) return true;
        auto instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE));
        WNDCLASSEXW wc{sizeof(wc)};
        wc.hInstance = instance;
        wc.lpszClassName = PreviewClass;
        wc.lpfnWndProc = Procedure;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        const DWORD style = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED;
        popup = CreateWindowExW(style, PreviewClass, L"", WS_POPUP,
                               placement.at.x, placement.at.y, placement.width, placement.height,
                               owner, nullptr, instance, this);
        return popup != nullptr;
    }

    void Hide() {
        CancelImage();
        glass.Detach();
        lastGlass = {};
        if (popup) DestroyWindow(popup);
        surface.Release();
        canvas.reset();
        blocks.clear();
        image = {};
        shown.reset();
        opacity = scroll = scrollMax = 0;
        loading = materialReady = imageSuspended = false;
        frameAt = 0;
    }

    bool Contains(POINT cursor) const {
        return popup && IsWindowVisible(popup) && WindowFromPoint(cursor) == popup;
    }

    void PrepareBlocks() {
        blocks.clear();
        if (shown->kind == IslandClip::Kind::Text) {
            // Keep DirectWrite layouts bounded for documents with many empty lines.
            const auto& text = shown->text;
            std::size_t start = 0, lines = 0;
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] != L'\n' && (text[i] != L'\r' || (i+1 < text.size() && text[i+1] == L'\n'))) continue;
                if (++lines != 256) continue;
                // Replace the block's final line break with the next block's baseline.
                const auto end = i && text[i] == L'\n' && text[i-1] == L'\r' ? i-1 : i;
                blocks.push_back({text.substr(start, end-start)});
                start = i+1;
                lines = 0;
            }
            blocks.push_back({text.substr(start)});
        } else if (shown->kind == IslandClip::Kind::Files) {
            for (const auto& path : shown->files) {
                const std::filesystem::path file(path);
                const auto name = file.filename().wstring();
                const auto extension = file.extension().wstring();
                const auto type = !extension.empty() ? extension :
                    name.empty() ? (english ? L"Folder" : L"文件夹") :
                    (english ? L"No extension" : L"无扩展名");
                blocks.push_back({(name.empty() ? path : name) + L"  ·  " + type + L"\n" + path});
            }
        }
    }

    bool Show(HWND owner, RECT row, const IslandDisplay& display, bool useEnglish) {
        RECT island{};
        MONITORINFO monitor{sizeof(monitor)};
        if (!GetWindowRect(owner, &island) ||
            !GetMonitorInfoW(MonitorFromRect(&row, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
        dpi = GetDpiForWindow(owner);
        if (!dpi) dpi = 96;
        placement = PlacePreview(monitor.rcWork, island, row, dpi, *candidate);
        if (!placement.width || !Create(owner)) return false;

        CancelImage();
        shown = candidate;
        english = useEnglish;
        material = display.material;
        BOOL systemMotion = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &systemMotion, 0);
        animated = systemMotion != FALSE;
        if (canvas) opacity = std::min(opacity, .85f);
        // Wrapped layouts and bitmap caches can contain clipboard data.
        canvas = std::make_unique<WidgetCanvas>();
        image = {};
        loading = imageSuspended = false;
        scroll = scrollMax = 0;
        PrepareBlocks();
        if (shown->kind == IslandClip::Kind::Image) RequestImage();
        needsDraw = true;
        return true;
    }

    bool Draw() {
        const float width = placement.width * 96.f / dpi;
        const float height = placement.height * 96.f / dpi;
        if (!canvas->Begin(width, height, dpi)) return false;
        canvas->Rounded({0, 0, width, height}, Radius, 0x27272a, materialReady ? .16f : .94f);
        canvas->Rounded({.7f, .7f, width - 1.4f, height - 1.4f}, Radius - .7f, 0x070709,
                        materialReady ? .77f : 1.f);
        // Leave the glass visible in the interior, with the same dark contrast as the island.
        if (materialReady) {
            // The rim is drawn separately so it doesn't cover the lens.
            canvas->Rounded({1.4f, 1.4f, width - 2.8f, height - 2.8f}, Radius - 1.4f, 0xffffff, .025f);
        }
        const WidgetRect body{Padding, BodyTop, width - 2 * Padding, height - BodyTop - Padding};
        std::wstring title;
        if (shown->kind == IslandClip::Kind::Image) {
            const unsigned w = image.width ? image.width : shown->imageWidth;
            const unsigned h = image.height ? image.height : shown->imageHeight;
            title = w && h ? std::to_wstring(w) + L" × " + std::to_wstring(h) : (english ? L"Image" : L"图片");
            if (image.bitmap) {
                const float fit = std::min({96.f / dpi, body.width / w, body.height / h});
                const float iw = w * fit, ih = h * fit;
                canvas->ImageFrame(image.bitmap, {body.x + (body.width - iw) / 2,
                    body.y + (body.height - ih) / 2, iw, ih});
            } else {
                canvas->Text(loading ? (english ? L"Loading image…" : L"正在读取原图…") :
                    (english ? L"Image unavailable" : L"无法读取原图"), body, TextSize, 0xffffff, .66f,
                    false, WidgetTextAlign::Center);
            }
        } else {
            const bool files = shown->kind == IslandClip::Kind::Files;
            title = files ? (english ? std::to_wstring(blocks.size()) + L" file(s)" :
                std::to_wstring(blocks.size()) + L" 个文件") : (english ? L"Text" : L"文本");
            const float wrap = body.width - 8;
            float fullHeight = 0;
            for (auto& block : blocks) {
                if (block.height <= 0) block.height = std::max(TextSize,
                    canvas->MeasureWrappedText(block.text, wrap, TextSize)) + (files ? 12.f : 0.f);
                fullHeight += block.height;
            }
            scrollMax = std::max(0.f, fullHeight - body.height);
            scroll = std::clamp(scroll, 0.f, scrollMax);
            float top = body.y - scroll;
            if (canvas->PushClip(body)) {
                for (const auto& block : blocks) {
                    if (top + block.height > body.y)
                        canvas->WrappedText(block.text, {body.x, top, wrap, block.height}, TextSize, 0xffffff, .93f);
                    top += block.height;
                    if (top >= body.y + body.height) break;
                }
                canvas->PopClip();
            }
            if (scrollMax > 0) {
                const float thumb = std::max(12.f, body.height * body.height / fullHeight);
                canvas->Rounded({body.x + body.width - 3, body.y + (body.height - thumb) * scroll / scrollMax,
                                 3, thumb}, 1.5f, 0xffffff, .3f);
            }
        }
        canvas->Text(title, {Padding, 11, width - 2 * Padding, 23}, 12, 0xffffff, .63f, true);
        WidgetBitmap pixels;
        return canvas->Finish(pixels) && surface.Upload(pixels);
    }

    void Scroll(int delta) {
        if (!shown || !delta || scrollMax <= 0) return;
        const float next = std::clamp(scroll - delta * 46.f / WHEEL_DELTA, 0.f, scrollMax);
        if (next == scroll) return;
        scroll = next;
        needsDraw = true;
    }

    void Present(ULONGLONG now, bool open) {
        ReceiveImage();
        const auto wasReady = materialReady;
        materialReady = material != IslandMaterial::None && glass.State() == WidgetMaterialState::Ready;
        if (materialReady != wasReady) needsDraw = true;
        const float previous = opacity;
        const float dt = frameAt ? static_cast<float>(std::min<ULONGLONG>(now-frameAt, 50)) : 16.f;
        frameAt = now;
        const float target = open ? 1.f : 0.f;
        opacity = animated ? opacity + (target-opacity) * (1.f - std::exp(-dt/46.f)) : target;
        if (std::abs(opacity-target) < .025f) opacity = target;
        if (!open && opacity <= 0) { Hide(); return; }
        if (needsDraw) {
            if (!Draw()) { Hide(); return; }
        } else if (previous == opacity) return;
        needsDraw = false;

        const LONG shift = std::lround(4.f * (1.f-opacity) * dpi / 96);
        const POINT at{placement.at.x + placement.dx * shift, placement.at.y + placement.dy * shift};
        if (!surface.Compose(popup, at, {placement.width, placement.height}, {},
                             static_cast<BYTE>(std::lround(opacity*255)))) {
            Hide();
            return;
        }
        if (!IsWindowVisible(popup)) ShowWindow(popup, SW_SHOWNOACTIVATE);
        if (material != IslandMaterial::None) {
            LumeMaterialParameters p{};
            p.size = sizeof(p);
            p.owner = popup;
            p.studioScope = glass_scope::DynamicIsland;
            p.opticalProfile = 5u;
            p.frosted = material == IslandMaterial::Frosted;
            p.lightForeground = 1;
            p.reducedMotion = animated ? 0u : 1u;
            p.cornerRadius = Radius;
            p.opacityEnabled = 1;
            p.opacity = opacity;
            p.contactX = -.62f;
            p.contactY = -.85f;
            SubmitMaterial(glass, p, lastGlass);
        }
    }

    void Track(HWND owner, std::shared_ptr<const IslandClip> entry, RECT row,
               const IslandDisplay& display, bool useEnglish, POINT cursor) {
        const auto now = GetTickCount64();
        if (candidate != entry) {
            candidate = std::move(entry);
            candidateAt = now;
        }
        const bool overPreview = Contains(cursor);
        if (candidate || overPreview) awayAt = 0;
        else if (!awayAt) awayAt = now;
        if (loading && !imageSuspended && candidate && candidate != shown) {
            CancelImage();
            imageSuspended = true;
        } else if (shown && imageSuspended && (candidate == shown || overPreview)) {
            imageSuspended = false;
            RequestImage();
        }
        if (candidate && candidate != shown && now - candidateAt >= HoverDelay) {
            if (!Show(owner, row, display, useEnglish)) {
                Hide();
                candidate.reset();
            }
        }
        if (shown) Present(now, !awayAt || now-awayAt < TransferDelay);
    }
};

IslandClipboardPreview::IslandClipboardPreview() : state_(std::make_unique<State>()) {}
IslandClipboardPreview::~IslandClipboardPreview() = default;
void IslandClipboardPreview::Track(HWND owner, std::shared_ptr<const IslandClip> hovered, RECT row,
                                   const IslandDisplay& display, bool english, POINT cursor) {
    state_->Track(owner, std::move(hovered), row, display, english, cursor);
}
bool IslandClipboardPreview::Active() const { return state_->candidate || state_->shown; }
bool IslandClipboardPreview::Contains(POINT cursor) const { return state_->Contains(cursor); }
void IslandClipboardPreview::Scroll(int delta) { state_->Scroll(delta); }
void IslandClipboardPreview::Close() {
    if (!Active()) return;
    state_->candidate.reset();
    state_->awayAt = 0;
    state_->Hide();
}
}  // namespace lume::platform::windows
