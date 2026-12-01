#include "platform/windows/dynamic_island/island_tools_data.h"

#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace lume::platform::windows;
using Microsoft::WRL::ComPtr;

namespace {
constexpr UINT Width = 96, Height = 48, Color = 0xff2080c0;

void Check(bool pass, const char* description) {
    if (!pass) throw std::runtime_error(description);
}

std::vector<unsigned char> Dib(bool v5) {
    BITMAPV5HEADER header{};
    header.bV5Size = v5 ? sizeof(header) : sizeof(BITMAPINFOHEADER);
    header.bV5Width = Width;
    header.bV5Height = -static_cast<LONG>(Height);
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = v5 ? BI_BITFIELDS : BI_RGB;
    header.bV5SizeImage = Width * Height * 4;
    header.bV5RedMask = 0x00ff0000;
    header.bV5GreenMask = 0x0000ff00;
    header.bV5BlueMask = 0x000000ff;
    header.bV5AlphaMask = 0xff000000;
    header.bV5CSType = LCS_sRGB;
    std::vector<unsigned char> bytes(header.bV5Size + header.bV5SizeImage);
    std::memcpy(bytes.data(), &header, header.bV5Size);
    for (std::size_t p = header.bV5Size; p < bytes.size(); p += 4)
        std::memcpy(bytes.data() + p, &Color, sizeof(Color));
    return bytes;
}

std::vector<unsigned char> Png() {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory))) && SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(Width, Height)), "PNG fixture setup");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    std::vector<UINT> pixels(Width * Height, Color);
    Check(SUCCEEDED(frame->SetPixelFormat(&format)) && IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA) &&
        SUCCEEDED(frame->WritePixels(Height, Width * 4, Width * Height * 4, reinterpret_cast<BYTE*>(pixels.data()))) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()), "PNG fixture encoding");
    STATSTG stat{};
    LARGE_INTEGER start{};
    Check(SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME)) && !stat.cbSize.HighPart &&
        SUCCEEDED(stream->Seek(start, STREAM_SEEK_SET, nullptr)), "PNG fixture stream");
    std::vector<unsigned char> encoded(stat.cbSize.LowPart);
    ULONG read = 0;
    Check(SUCCEEDED(stream->Read(encoded.data(), stat.cbSize.LowPart, &read)) &&
        read == stat.cbSize.LowPart, "PNG fixture bytes");
    return encoded;
}

void Verify(IslandClip::ImageType type, std::vector<unsigned char> data) {
    IslandClip clip;
    clip.kind = IslandClip::Kind::Image;
    clip.imageType = type;
    auto thumbnail = std::make_shared<WidgetBitmap>();
    thumbnail->width = thumbnail->height = 1;
    thumbnail->pixels = {0xffff0000};
    clip.thumbnail = std::move(thumbnail);
    int reads = 0;
    clip.loadImage = [bytes = std::move(data), &reads] { ++reads; return bytes; };

    const auto scaled = DecodeIslandClipPreview(clip, 90, 30);
    Check(reads == 1 && scaled.width == Width && scaled.height == Height,
        "original lazy image read and original resolution");
    Check(scaled.bitmap && scaled.bitmap->width == 60 && scaled.bitmap->height == 30,
        "non-square original scales to fit both dimensions");
    Check(std::all_of(scaled.bitmap->pixels.begin(), scaled.bitmap->pixels.end(),
        [](auto pixel) { return pixel == Color; }), "pixels come from original rather than the red thumbnail");
    const auto full = DecodeIslandClipPreview(clip, 500, 500);
    Check(full.bitmap && full.bitmap->width == Width && full.bitmap->height == Height,
        "small images are never enlarged");
}
}

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    int result = 0;
    try {
        Verify(IslandClip::ImageType::Dib, Dib(false));
        Verify(IslandClip::ImageType::DibV5, Dib(true));
        Verify(IslandClip::ImageType::Png, Png());
        IslandClip damaged;
        damaged.kind = IslandClip::Kind::Image;
        damaged.image = {1, 2, 3};
        Check(!DecodeIslandClipPreview(damaged, 500, 500).bitmap, "invalid images fail safely");
        std::cout << "PASS: PNG, DIB, DIBV5, lazy original, aspect ratio, no upscale and invalid payload\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    CoUninitialize();
    return result;
}
