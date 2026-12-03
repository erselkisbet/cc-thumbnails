#include "Preview.h"
#include <shlwapi.h>
#include <winrt/base.h>
#include <iostream>
#include <filesystem>
#include <algorithm>

int wmain(int argc,wchar_t** argv) {
    if (argc!=3) { std::wcerr << L"Usage: CCThumbnails.Inspect.exe input.psd|psb|ai output.png\n"; return 2; }
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    winrt::com_ptr<IStream> stream;
    auto hr=SHCreateStreamOnFileEx(argv[1],STGM_READ|STGM_SHARE_DENY_NONE,FILE_ATTRIBUTE_NORMAL,FALSE,nullptr,stream.put());
    HBITMAP bitmap=nullptr; WTS_ALPHATYPE alpha{};
    auto extension=std::filesystem::path(argv[1]).extension().wstring();
    std::transform(extension.begin(),extension.end(),extension.begin(),::towlower);
    if (SUCCEEDED(hr)) hr=(extension==L".prproj" || extension==L".aep" || extension==L".aepx" || extension==L".aet")
        ? cc::MakeSidecarThumbnail(argv[1],512,&bitmap,&alpha) : cc::MakeThumbnail(stream.get(),512,&bitmap,&alpha);
    if (SUCCEEDED(hr)) hr=cc::SavePng(bitmap,argv[2]);
    if (bitmap) DeleteObject(bitmap);
    if (FAILED(hr)) { std::wcerr << L"No usable preview (HRESULT 0x" << std::hex << unsigned(hr) << L").\n"; return 1; }
    std::wcout << L"Preview saved.\n"; return 0;
}
