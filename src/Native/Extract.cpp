#include "Preview.h"
#include <winrt/base.h>
#include <wincrypt.h>
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace cc {
namespace {
class Reader {
    IStream* stream;
    uint64_t position = 0;
public:
    uint64_t length;
    explicit Reader(IStream* s) : stream(s) {
        STATSTG stat{};
        winrt::check_hresult(s->Stat(&stat, STATFLAG_NONAME));
        length = stat.cbSize.QuadPart;
        seek(0);
    }
    uint64_t tell() const { return position; }
    void seek(uint64_t offset) {
        if (offset > length || offset > INT64_MAX) throw std::runtime_error("Invalid file offset");
        LARGE_INTEGER at{}; at.QuadPart = static_cast<LONGLONG>(offset);
        winrt::check_hresult(stream->Seek(at, STREAM_SEEK_SET, nullptr)); position = offset;
    }
    void skip(uint64_t count) { if (count > length - position) throw std::runtime_error("Truncated file"); seek(position + count); }
    void read(void* output, uint32_t count) {
        if (count > length - position) throw std::runtime_error("Truncated file");
        ULONG actual = 0;
        winrt::check_hresult(stream->Read(output, count, &actual));
        if (actual != count) throw std::runtime_error("Truncated stream");
        position += count;
    }
    uint16_t u16() { uint8_t b[2]; read(b,2); return uint16_t((b[0]<<8)|b[1]); }
    uint32_t u32() { uint8_t b[4]; read(b,4); return (uint32_t(b[0])<<24)|(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3]; }
    std::vector<uint8_t> bytes(uint32_t n) { std::vector<uint8_t> result(n); read(result.data(),n); return result; }
};

Preview Psd(Reader& r) {
    const auto version = r.u16();
    if (version != 1 && version != 2) throw std::runtime_error("Unsupported PSD version");
    r.skip(20); // reserved, channels, height, width, depth, color mode
    const auto colorLength = r.u32(); r.skip(colorLength);
    const auto resourcesLength = r.u32();
    if (resourcesLength > r.length - r.tell()) throw std::runtime_error("Invalid resource section");
    const auto end = r.tell() + resourcesLength;
    uint32_t blocks = 0;
    Preview legacy;
    while (r.tell() < end) {
        if (++blocks > 65536 || end - r.tell() < 12) throw std::runtime_error("Invalid resource table");
        if (r.u32() != 0x3842494d) throw std::runtime_error("Invalid resource signature");
        const auto id = r.u16();
        uint8_t nameLength; r.read(&nameLength,1);
        r.skip(nameLength + ((nameLength + 1) & 1));
        if (r.tell() > end || end - r.tell() < 4) throw std::runtime_error("Invalid resource name");
        const auto size = r.u32();
        if (size > end - r.tell()) throw std::runtime_error("Invalid resource length");
        const auto next = r.tell() + size + (size & 1);
        if (next > end) throw std::runtime_error("Invalid resource padding");
        if ((id == 1036 || id == 1033) && size >= 28 && size <= MaxEncodedPreview + 28) {
            const auto format = r.u32();
            const auto width = r.u32(), height = r.u32();
            r.skip(8); // row bytes, decoded size
            const auto compressed = r.u32();
            const auto bits = r.u16(), planes = r.u16();
            if (format == 1 && width > 0 && height > 0 && width <= 8192 && height <= 8192 &&
                bits == 24 && planes == 1 && compressed > 0 && compressed <= size - 28) {
                Preview result{r.bytes(compressed), id == 1033};
                if (id == 1036) return result;
                legacy = std::move(result);
            }
        }
        r.seek(next);
    }
    return legacy;
}

Preview Xmp(const std::vector<uint8_t>& data) {
    const std::string text(data.begin(), data.end());
    // XMP Thumbnail.image uses these standard prefixes in Adobe files.
    for (const auto* prefix : {"xmpGImg", "xapGImg"}) {
        std::string open = std::string("<") + prefix + ":image>";
        std::string close = std::string("</") + prefix + ":image>";
        auto at = text.find(open);
        if (at == std::string::npos) continue;
        at += open.size();
        auto end = text.find(close, at);
        if (end == std::string::npos || end - at > MaxEncodedPreview) continue;
        DWORD size = 0;
        auto encoded = text.substr(at, end - at);
        if (!CryptStringToBinaryA(encoded.data(), static_cast<DWORD>(encoded.size()), CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) || size > MaxEncodedPreview) continue;
        Preview result; result.bytes.resize(size);
        if (CryptStringToBinaryA(encoded.data(), static_cast<DWORD>(encoded.size()), CRYPT_STRING_BASE64, result.bytes.data(), &size, nullptr, nullptr)) return result;
    }
    return {};
}
Preview InDesign(Reader& r) {
    constexpr std::array<uint8_t,16> magic{6,6,0xed,0xf5,0xd8,0x1d,0x46,0xe5,0xbd,0x31,0xef,0xe7,0xfe,0x74,0xb7,0x1d};
    constexpr std::array<uint8_t,16> objectMagic{0xde,0x39,0x39,0x79,0x51,0x88,0x4b,0x6c,0x8e,0x63,0xee,0xf8,0xae,0xe0,0xdd,0x38};
    constexpr std::array<uint8_t,16> trailerMagic{0xfd,0xce,0xdb,0x70,0xf7,0x86,0x4b,0x4f,0xa4,0xd3,0xc7,0x28,0xb3,0x41,0x71,6};
    if (r.length<8192) return {};
    r.seek(0);auto pages=r.bytes(8192);
    if (!std::equal(magic.begin(),magic.end(),pages.begin()) || !std::equal(magic.begin(),magic.end(),pages.begin()+4096)) return {};
    auto le=[](const uint8_t* p,int n) { uint64_t v=0;for(int i=0;i<n;i++) v|=uint64_t(p[i])<<(8*i);return v; };
    const auto* current=pages.data()+(le(pages.data()+4360,8)>le(pages.data()+264,8)?4096:0);
    auto count=le(current+280,4);
    if(count<2 || count>r.length/4096) return {};
    r.seek(count*4096);
    uint64_t readBudget=8*1024*1024;
    for(unsigned i=0;i<4096 && r.length-r.tell()>=64;i++) {
        auto header=r.bytes(32);
        if(!std::equal(objectMagic.begin(),objectMagic.end(),header.begin())) break;
        auto length=le(header.data()+24,4);
        if(length>r.length-r.tell()-32) return {};
        auto end=r.tell()+length;
        Preview preview;
        if(length<=MaxEncodedPreview && length<=readBudget) { readBudget-=length;preview=Xmp(r.bytes(static_cast<uint32_t>(length))); }
        r.seek(end);auto trailer=r.bytes(32);
        if(!std::equal(trailerMagic.begin(),trailerMagic.end(),trailer.begin())) return {};
        if(!preview.bytes.empty()) return preview;
    }
    return {};
}
}
Preview ExtractEmbedded(IStream* stream) {
    Reader r(stream);
    if (r.length < 4) return {};
    auto signature=r.u32();
    if (signature == 0x38425053) return Psd(r);
    if (signature == 0x0606edf5) return InDesign(r);
    r.seek(0);
    const auto count = static_cast<uint32_t>(std::min<uint64_t>(r.length, MaxEncodedPreview));
    auto result = Xmp(r.bytes(count));
    if (!result.bytes.empty()) return result;
    if (r.length > count) {
        r.seek(std::max<uint64_t>(count, r.length > MaxEncodedPreview ? r.length - MaxEncodedPreview : 0));
        result = Xmp(r.bytes(static_cast<uint32_t>(r.length - r.tell())));
    }
    return result;
}
}
