#include "Preview.h"
#include <wincodec.h>
#include <shcore.h>
#include <shlwapi.h>
#include <roapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <filesystem>

namespace cc {
namespace {
using namespace winrt;
using namespace winrt::Windows::Storage::Streams;
using namespace winrt::Windows::Data::Pdf;
constexpr uint64_t MaxPdfBytes = 256ull * 1024 * 1024;
struct RuntimeScope {
    RuntimeScope() { check_hresult(RoInitialize(RO_INIT_MULTITHREADED)); }
    ~RuntimeScope() { RoUninitialize(); }
};

void KeepTimedOutModuleLoaded() {
    // A canceled WinRT operation may still invoke its completion delegate. Do not
    // let COM unload the delegate's code in that exceptional case. The surrogate
    // owns this module until it exits; ordinary requests remain unloadable.
    HMODULE module{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&KeepTimedOutModuleLoaded), &module);
}

template<class T> auto Wait(T const& operation) {
    if (operation.wait_for(std::chrono::seconds(3)) == winrt::Windows::Foundation::AsyncStatus::Started) {
        KeepTimedOutModuleLoaded();
        operation.Cancel();
        throw_hresult(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return operation.GetResults();
}

com_ptr<IStream> RenderPdf(IStream* stream, UINT size) {
    RuntimeScope runtime;
    STATSTG stat{}; check_hresult(stream->Stat(&stat, STATFLAG_NONAME));
    if (stat.cbSize.QuadPart > MaxPdfBytes) throw_hresult(HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE));
    LARGE_INTEGER zero{}; check_hresult(stream->Seek(zero, STREAM_SEEK_SET, nullptr));
    char header[1024]{}; ULONG read = 0;
    check_hresult(stream->Read(header, sizeof(header), &read));
    if (std::string(header, read).find("%PDF-") == std::string::npos) throw_hresult(WINCODEC_ERR_BADHEADER);
    check_hresult(stream->Seek(zero, STREAM_SEEK_SET, nullptr));
    IRandomAccessStream input{nullptr};
    check_hresult(CreateRandomAccessStreamOverStream(stream, BSOS_DEFAULT, guid_of<IRandomAccessStream>(), put_abi(input)));
    auto document = Wait(PdfDocument::LoadFromStreamAsync(input));
    if (!document.PageCount()) throw_hresult(WINCODEC_ERR_BADIMAGE);
    auto page = document.GetPage(0);
    auto dimensions = page.Size();
    if (!std::isfinite(dimensions.Width) || !std::isfinite(dimensions.Height) || dimensions.Width <= 0 || dimensions.Height <= 0) throw_hresult(WINCODEC_ERR_BADIMAGE);
    auto scale = double(size) / std::max(dimensions.Width, dimensions.Height);
    PdfPageRenderOptions options;
    options.DestinationWidth(std::max(1u, static_cast<UINT>(dimensions.Width * scale)));
    options.DestinationHeight(std::max(1u, static_cast<UINT>(dimensions.Height * scale)));
    InMemoryRandomAccessStream output;
    Wait(page.RenderToStreamAsync(output, options));
    page.Close(); output.Seek(0);
    com_ptr<IStream> encoded;
    check_hresult(CreateStreamOverRandomAccessStream(get_unknown(output), __uuidof(IStream), encoded.put_void()));
    return encoded;
}

HBITMAP Decode(IStream* encoded, UINT size, bool swap) {
    com_ptr<IWICImagingFactory> factory;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.put())));
    com_ptr<IWICBitmapDecoder> decoder;
    check_hresult(factory->CreateDecoderFromStream(encoded, nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
    com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(decoder->GetFrame(0, frame.put()));
    UINT width=0,height=0; check_hresult(frame->GetSize(&width,&height));
    if (!width || !height || width > 8192 || height > 8192 || uint64_t(width)*height > 32ull*1024*1024) throw_hresult(WINCODEC_ERR_IMAGESIZEOUTOFRANGE);
    double scale = std::min(1.0, double(size) / std::max(width, height));
    width = std::max(1u, static_cast<UINT>(width*scale));
    height = std::max(1u, static_cast<UINT>(height*scale));
    com_ptr<IWICBitmapScaler> scaler;
    check_hresult(factory->CreateBitmapScaler(scaler.put()));
    check_hresult(scaler->Initialize(frame.get(), width, height, WICBitmapInterpolationModeFant));
    com_ptr<IWICFormatConverter> converter;
    check_hresult(factory->CreateFormatConverter(converter.put()));
    check_hresult(converter->Initialize(scaler.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-static_cast<LONG>(height); info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if (!bitmap) throw_hresult(E_OUTOFMEMORY);
    auto hr=converter->CopyPixels(nullptr,width*4,width*height*4,static_cast<BYTE*>(pixels));
    if (FAILED(hr)) { DeleteObject(bitmap); check_hresult(hr); }
    if (swap) {
        auto bytes=static_cast<BYTE*>(pixels);
        for (size_t i=0;i<size_t(width)*height*4;i+=4) std::swap(bytes[i],bytes[i+2]);
    }
    return bitmap;
}
}

HRESULT MakeThumbnail(IStream* stream, UINT size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept {
    if (!bitmap || !alpha) return E_POINTER;
    *bitmap=nullptr; *alpha=WTSAT_UNKNOWN;
    if (!stream) return E_UNEXPECTED;
    if (!size) return E_INVALIDARG;
    size=std::min(size,1024u);
    try {
        auto preview=ExtractEmbedded(stream);
        if (!preview.bytes.empty()) {
            com_ptr<IStream> encoded;
            encoded.attach(SHCreateMemStream(preview.bytes.data(),static_cast<UINT>(preview.bytes.size())));
            if (!encoded) return E_OUTOFMEMORY;
            try { *bitmap=Decode(encoded.get(),size,preview.swapRedBlue); }
            catch (...) { /* Corrupt AI XMP may still have a usable PDF representation. */ }
        }
        if (!*bitmap) {
            auto encoded=RenderPdf(stream,size);
            *bitmap=Decode(encoded.get(),size,false);
        }
        *alpha=WTSAT_ARGB;
        return S_OK;
    } catch (...) { return winrt::to_hresult(); }
}

HRESULT MakeSidecarThumbnail(const wchar_t* path, UINT size, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) noexcept {
    if (!bitmap || !alpha) return E_POINTER;
    *bitmap=nullptr; *alpha=WTSAT_UNKNOWN;
    if (!path || !size) return E_INVALIDARG;
    try {
        std::filesystem::path project(path);
        auto extension=project.extension().wstring();
        std::transform(extension.begin(),extension.end(),extension.begin(),::towlower);
        if (extension!=L".prproj" && extension!=L".aep" && extension!=L".aepx" && extension!=L".aet") return E_INVALIDARG;
        if (!project.is_absolute() || !std::filesystem::is_regular_file(project)) return E_INVALIDARG;
        for (auto suffix : {L".png",L".jpg",L".jpeg"}) {
            auto preview=project;preview+=suffix;
            if (!std::filesystem::is_regular_file(preview) || std::filesystem::file_size(preview)>MaxEncodedPreview) continue;
            winrt::com_ptr<IStream> input;
            winrt::check_hresult(SHCreateStreamOnFileEx(preview.c_str(),STGM_READ|STGM_SHARE_DENY_NONE,0,FALSE,nullptr,input.put()));
            try { *bitmap=Decode(input.get(),std::min(size,1024u),false); *alpha=WTSAT_ARGB;return S_OK; }
            catch (...) { /* Try the next explicitly named preview. */ }
        }
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    } catch (...) { return winrt::to_hresult(); }
}

HRESULT SavePng(HBITMAP bitmap, const wchar_t* path) noexcept {
    try {
        winrt::com_ptr<IWICImagingFactory> factory;
        winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
        winrt::com_ptr<IWICBitmap> source;
        winrt::check_hresult(factory->CreateBitmapFromHBITMAP(bitmap,nullptr,WICBitmapUseAlpha,source.put()));
        winrt::com_ptr<IWICStream> stream;
        winrt::check_hresult(factory->CreateStream(stream.put()));
        winrt::check_hresult(stream->InitializeFromFilename(path,GENERIC_WRITE));
        winrt::com_ptr<IWICBitmapEncoder> encoder;
        winrt::check_hresult(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.put()));
        winrt::check_hresult(encoder->Initialize(stream.get(),WICBitmapEncoderNoCache));
        winrt::com_ptr<IWICBitmapFrameEncode> frame;
        winrt::check_hresult(encoder->CreateNewFrame(frame.put(),nullptr));
        winrt::check_hresult(frame->Initialize(nullptr));
        winrt::check_hresult(frame->WriteSource(source.get(),nullptr));
        winrt::check_hresult(frame->Commit()); winrt::check_hresult(encoder->Commit());
        return S_OK;
    } catch (...) { return winrt::to_hresult(); }
}
}
