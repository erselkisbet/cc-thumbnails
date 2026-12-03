#include "../src/Native/Preview.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <winrt/base.h>
#include <filesystem>
#include <iostream>

// Opt-in integration test: creates ONLY a private test extension and this
// provider's CLSID, refuses pre-existing keys, and removes both on every exit.
struct TestKey {
    std::wstring path;
    HKEY key=nullptr;
    TestKey(std::wstring p) : path(std::move(p)) {
        DWORD disposition{};
        winrt::check_win32(RegCreateKeyExW(HKEY_CURRENT_USER,path.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&key,&disposition));
        if (disposition!=REG_CREATED_NEW_KEY) { RegCloseKey(key);key=nullptr;throw std::runtime_error("Test refuses to overwrite an existing registration"); }
    }
    void set(const wchar_t* child,const wchar_t* name,const std::wstring& value) {
        HKEY target{};winrt::check_win32(RegCreateKeyExW(key,child,0,nullptr,0,KEY_SET_VALUE,nullptr,&target,nullptr));
        auto result=RegSetValueExW(target,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)));
        RegCloseKey(target);winrt::check_win32(result);
    }
    ~TestKey() { if (key) { RegCloseKey(key);RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str());SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr); } }
};

int wmain(int argc,wchar_t** argv) {
    try {
        if (argc!=3) return 2;
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        TestKey clsid(L"Software\\Classes\\CLSID\\{7767D830-15C5-4BB8-A231-4E57F335A819}");
        clsid.set(L"InprocServer32",nullptr,std::filesystem::absolute(argv[2]).wstring());
        clsid.set(L"InprocServer32",L"ThreadingModel",L"Free");
        TestKey extension(L"Software\\Classes\\.ccthumbnailtest");
        extension.set(L"shellex\\{E357FCCD-A995-4576-B01F-234630154E96}",nullptr,L"{7767D830-15C5-4BB8-A231-4E57F335A819}");
        SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
        winrt::com_ptr<IThumbnailCache> cache;
        winrt::check_hresult(CoCreateInstance(CLSID_LocalThumbnailCache,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(cache.put())));
        std::filesystem::path folder=argv[1];
        for (auto file : {L"sample.psd",L"sample.psb",L"sample.ai"}) {
            auto source=folder/file;auto test=folder/(std::wstring(file)+L".ccthumbnailtest");
            std::filesystem::copy_file(source,test,std::filesystem::copy_options::overwrite_existing);
            try {
                winrt::com_ptr<IShellItem> item;winrt::check_hresult(SHCreateItemFromParsingName(test.c_str(),nullptr,IID_PPV_ARGS(item.put())));
                winrt::com_ptr<ISharedBitmap> shared;WTS_CACHEFLAGS flags{};WTS_THUMBNAILID id{};
                winrt::check_hresult(cache->GetThumbnail(item.get(),256,WTS_FORCEEXTRACTION,shared.put(),&flags,&id));
                HBITMAP bitmap{};winrt::check_hresult(shared->GetSharedBitmap(&bitmap));
                BITMAP info{};GetObject(bitmap,sizeof(info),&info);
                std::wcout<<file<<L": shell bitmap "<<info.bmWidth<<L" x "<<info.bmHeight<<L"\n";
                // The cache may return the next larger cached size. Check content
                // proportions and bounded dimensions rather than an exact size.
                if (info.bmWidth<128 || info.bmWidth>1024 || info.bmHeight<72 || info.bmHeight>1024 ||
                    std::abs(double(info.bmWidth)/info.bmHeight - 320.0/180.0)>0.03)
                    throw std::runtime_error("Unexpected shell thumbnail dimensions");
                std::wcout<<L"PASS: Windows thumbnail cache extracted "<<file<<L" through the registered provider.\n";
            } catch (...) { std::filesystem::remove(test);throw; }
            std::filesystem::remove(test);
        }
        return 0;
    } catch (winrt::hresult_error const& e) { std::wcerr<<L"Shell integration HRESULT 0x"<<std::hex<<unsigned(e.code())<<L": "<<e.message().c_str()<<L"\n";return 1; }
      catch (std::exception const& e) { std::cerr<<e.what()<<"\n";return 1; }
}
