#pragma once
#include <windows.h>
#include <objidl.h>
#include <thumbcache.h>
#include <cstdint>
#include <vector>
#include <string>

namespace cc {
inline constexpr GUID ProviderId{0x7767d830,0x15c5,0x4bb8,{0xa2,0x31,0x4e,0x57,0xf3,0x35,0xa8,0x19}};
inline constexpr GUID SidecarProviderId{0x28514b21,0x93ab,0x4b63,{0xb8,0xe3,0x89,0xd2,0x1b,0xb3,0xf1,0x19}};
inline constexpr uint32_t MaxEncodedPreview = 4 * 1024 * 1024;
struct Preview { std::vector<uint8_t> bytes; bool swapRedBlue = false; };
Preview ExtractEmbedded(IStream* stream);
HRESULT MakeThumbnail(IStream* stream, UINT size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept;
HRESULT SavePng(HBITMAP bitmap, const wchar_t* path) noexcept;
HRESULT MakeSidecarThumbnail(const wchar_t* path, UINT size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept;
}
