#include "Preview.h"
#include <propsys.h>
#include <winrt/base.h>
#include <atomic>
#include <new>
#include <mutex>
#include <shobjidl.h>

namespace {
std::atomic<long> objects{0};
class Provider final : public IThumbnailProvider, public IInitializeWithStream, public IInitializeWithItem {
    std::atomic<ULONG> references{1};
    winrt::com_ptr<IStream> stream;
    std::mutex streamMutex;
    bool sidecar;
    std::wstring path;
public:
    explicit Provider(bool useSidecar) : sidecar(useSidecar) { ++objects; }
    ~Provider() { --objects; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id==IID_IUnknown || id==__uuidof(IThumbnailProvider)) *out=static_cast<IThumbnailProvider*>(this);
        else if (!sidecar && id==__uuidof(IInitializeWithStream)) *out=static_cast<IInitializeWithStream*>(this);
        else if (sidecar && id==__uuidof(IInitializeWithItem)) *out=static_cast<IInitializeWithItem*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override { auto n=--references; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE Initialize(IStream* input,DWORD) override {
        std::lock_guard lock(streamMutex);
        if (stream) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        if (!input) return E_POINTER;
        stream.copy_from(input); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT size,HBITMAP* bitmap,WTS_ALPHATYPE* alpha) override {
        std::lock_guard lock(streamMutex);
        if (sidecar) return cc::MakeSidecarThumbnail(path.c_str(),size,bitmap,alpha);
        return cc::MakeThumbnail(stream.get(),size,bitmap,alpha);
    }
    HRESULT STDMETHODCALLTYPE Initialize(IShellItem* item,DWORD) override {
        std::lock_guard lock(streamMutex);
        if (!item) return E_POINTER;
        if (!path.empty()) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        PWSTR name=nullptr;
        auto hr=item->GetDisplayName(SIGDN_FILESYSPATH,&name);
        if (FAILED(hr)) return hr;
        try { path=name;CoTaskMemFree(name);return S_OK; }
        catch (...) { CoTaskMemFree(name);return E_OUTOFMEMORY; }
    }
};
class Factory final : public IClassFactory {
    std::atomic<ULONG> references{1};
    bool sidecar;
public:
    explicit Factory(bool useSidecar) : sidecar(useSidecar) { ++objects; }
    ~Factory() { --objects; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if (!out) return E_POINTER; *out=nullptr;
        if (id!=IID_IUnknown && id!=IID_IClassFactory) return E_NOINTERFACE;
        *out=static_cast<IClassFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override { auto n=--references; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID id,void** out) override {
        if (!out) return E_POINTER; *out=nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto p=new(std::nothrow) Provider(sidecar);
        if (!p) return E_OUTOFMEMORY;
        auto hr=p->QueryInterface(id,out); p->Release(); return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override { objects += lock ? 1 : -1; return S_OK; }
};
}
extern "C" HRESULT __stdcall DllGetClassObject(REFCLSID clsid,REFIID id,void** out) {
    if (!out) return E_POINTER; *out=nullptr;
    if (clsid!=cc::ProviderId && clsid!=cc::SidecarProviderId) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory=new(std::nothrow) Factory(clsid==cc::SidecarProviderId);
    if (!factory) return E_OUTOFMEMORY;
    auto hr=factory->QueryInterface(id,out); factory->Release(); return hr;
}
extern "C" HRESULT __stdcall DllCanUnloadNow() { return objects==0 ? S_OK : S_FALSE; }
