#include "../src/Native/Preview.h"
#include <winrt/base.h>
#include <propsys.h>
#include <shlwapi.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <wincrypt.h>

using Bytes=std::vector<uint8_t>;
void check(bool ok,const char* message) { if (!ok) throw std::runtime_error(message); }
void u16(Bytes& b,uint16_t n) { b.push_back(uint8_t(n>>8)); b.push_back(uint8_t(n)); }
void u32(Bytes& b,uint32_t n) { u16(b,uint16_t(n>>16)); u16(b,uint16_t(n)); }
Bytes psd(const Bytes& jpeg,uint16_t version,uint16_t id=1036) {
    Bytes b; u32(b,0x38425053); u16(b,version); b.resize(12); u16(b,3);
    u32(b,180); u32(b,320); u16(b,8); u16(b,3); u32(b,0);
    Bytes r; u32(r,0x3842494d); u16(r,id); u16(r,0); u32(r,uint32_t(jpeg.size()+28));
    u32(r,1);u32(r,320);u32(r,180);u32(r,960);u32(r,172800);u32(r,uint32_t(jpeg.size()));u16(r,24);u16(r,1);
    r.insert(r.end(),jpeg.begin(),jpeg.end()); if (r.size()&1) r.push_back(0);
    u32(b,uint32_t(r.size()));b.insert(b.end(),r.begin(),r.end()); return b;
}
winrt::com_ptr<IStream> memory(const Bytes& b) { winrt::com_ptr<IStream> s;s.attach(SHCreateMemStream(b.data(),UINT(b.size())));check(bool(s),"memory stream");return s; }
void save(const std::filesystem::path& p,const Bytes& b) { std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size()); }
Bytes pdf() {
    std::string s="%PDF-1.4\n";
    std::vector<size_t> offsets{0};
    auto object=[&](int id,std::string body) { offsets.push_back(s.size()); s+=std::to_string(id)+" 0 obj\n"+body+"\nendobj\n"; };
    object(1,"<< /Type /Catalog /Pages 2 0 R >>");
    object(2,"<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
    object(3,"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 320 180] /Resources << >> /Contents 4 0 R >>");
    std::string content="0.15 0.4 0.9 rg 0 0 320 180 re f\n1 0.6 0.35 rg 160 0 160 180 re f\n";
    object(4,"<< /Length "+std::to_string(content.size())+" >>\nstream\n"+content+"endstream");
    auto xref=s.size();s+="xref\n0 5\n0000000000 65535 f \n";
    for (size_t i=1;i<offsets.size();i++) { std::ostringstream line;line<<std::setw(10)<<std::setfill('0')<<offsets[i]<<" 00000 n \n";s+=line.str(); }
    s+="trailer\n<< /Size 5 /Root 1 0 R >>\nstartxref\n"+std::to_string(xref)+"\n%%EOF\n";
    return Bytes(s.begin(),s.end());
}
int wmain(int argc,wchar_t** argv) {
    try {
        check(argc==3,"fixtures and provider path required");
        winrt::check_hresult(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        std::filesystem::path fixtures=argv[1];
        std::ifstream input(fixtures/L"preview.jpg",std::ios::binary);
        Bytes jpeg((std::istreambuf_iterator<char>(input)),{});check(!jpeg.empty(),"JPEG fixture");
        for (auto version : {1,2}) {
            auto data=psd(jpeg,uint16_t(version));auto s=memory(data);
            check(cc::ExtractEmbedded(s.get()).bytes==jpeg,"PSD/PSB embedded extraction");
            save(fixtures/(version==1?L"sample.psd":L"sample.psb"),data);
            HBITMAP bitmap=nullptr;WTS_ALPHATYPE alpha{};
            check(SUCCEEDED(cc::MakeThumbnail(s.get(),128,&bitmap,&alpha)),"PSD/PSB render");
            BITMAP info{};GetObject(bitmap,sizeof(info),&info);check(info.bmWidth==128 && info.bmHeight==72,"thumbnail aspect ratio");
            DeleteObject(bitmap);
            // Every truncation of the resource header must fail safely.
            for(size_t n=0;n<80;n++) { auto cut=Bytes(data.begin(),data.begin()+n);auto stream=memory(cut);try { cc::ExtractEmbedded(stream.get()); } catch (...) {} }
        }
        auto legacy=memory(psd(jpeg,1,1033));check(cc::ExtractEmbedded(legacy.get()).swapRedBlue,"legacy channel order");
        DWORD encodedSize=0;CryptBinaryToStringA(jpeg.data(),DWORD(jpeg.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,nullptr,&encodedSize);
        std::string encoded(encodedSize,'\0');check(CryptBinaryToStringA(jpeg.data(),DWORD(jpeg.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,encoded.data(),&encodedSize),"base64 encode");encoded.resize(encodedSize);
        if (!encoded.empty() && encoded.back()=='\0') encoded.pop_back();
        auto xmp=std::string("%!PS-Adobe-3.0\n<xmpGImg:image>")+encoded+"</xmpGImg:image>";
        Bytes xmpBytes(xmp.begin(),xmp.end());auto xmpStream=memory(xmpBytes);
        check(cc::ExtractEmbedded(xmpStream.get()).bytes==jpeg,"AI XMP extraction");save(fixtures/L"embedded-preview.ai",xmpBytes);
        Bytes ind(8192,0);
        Bytes magic{6,6,0xed,0xf5,0xd8,0x1d,0x46,0xe5,0xbd,0x31,0xef,0xe7,0xfe,0x74,0xb7,0x1d};
        std::copy(magic.begin(),magic.end(),ind.begin());std::copy(magic.begin(),magic.end(),ind.begin()+4096);
        ind[280]=2;ind[4376]=2;
        Bytes object{0xde,0x39,0x39,0x79,0x51,0x88,0x4b,0x6c,0x8e,0x63,0xee,0xf8,0xae,0xe0,0xdd,0x38};object.resize(32);
        for(int i=0;i<4;i++) object[24+i]=uint8_t(xmpBytes.size()>>(8*i));
        ind.insert(ind.end(),object.begin(),object.end());ind.insert(ind.end(),xmpBytes.begin(),xmpBytes.end());
        Bytes trailer{0xfd,0xce,0xdb,0x70,0xf7,0x86,0x4b,0x4f,0xa4,0xd3,0xc7,0x28,0xb3,0x41,0x71,6};trailer.resize(32);ind.insert(ind.end(),trailer.begin(),trailer.end());
        auto indStream=memory(ind);check(cc::ExtractEmbedded(indStream.get()).bytes==jpeg,"InDesign object XMP preview");save(fixtures/L"sample.indd",ind);
        ind.back()=1;ind[ind.size()-32]=0;auto brokenInd=memory(ind);check(cc::ExtractEmbedded(brokenInd.get()).bytes.empty(),"InDesign invalid trailer rejected");
        for(auto name : {L"sample.prproj",L"sample.aep",L"sample.aepx",L"sample.aet"}) {
            auto project=fixtures/name;save(project,Bytes{'t','e','s','t'});
            auto sidecar=project;sidecar+=L".jpg";save(sidecar,jpeg);
            HBITMAP thumb=nullptr;WTS_ALPHATYPE type{};
            check(SUCCEEDED(cc::MakeSidecarThumbnail(project.c_str(),128,&thumb,&type)),"adjacent JPEG preview");DeleteObject(thumb);
            std::filesystem::remove(sidecar);
            check(FAILED(cc::MakeSidecarThumbnail(project.c_str(),128,&thumb,&type)) && !thumb,"missing adjacent preview fallback");
            save(sidecar,jpeg);
        }
        Bytes tail(5*1024*1024,' ');tail.insert(tail.end(),xmpBytes.begin(),xmpBytes.end());auto tailStream=memory(tail);
        check(cc::ExtractEmbedded(tailStream.get()).bytes==jpeg,"AI tail XMP extraction");
        auto bad=psd(jpeg,3);auto invalid=memory(bad);bool rejected=false;
        try { cc::ExtractEmbedded(invalid.get()); } catch (...) { rejected=true; }check(rejected,"unsupported PSD version");
        auto ai=pdf();save(fixtures/L"sample.ai",ai);auto stream=memory(ai);
        HBITMAP bitmap=nullptr;WTS_ALPHATYPE alpha{};
        auto hr=cc::MakeThumbnail(stream.get(),256,&bitmap,&alpha);
        if (FAILED(hr)) std::cerr<<"PDF HRESULT: "<<std::hex<<unsigned(hr)<<"\n";
        check(SUCCEEDED(hr),"PDF-compatible AI render");
        check(SUCCEEDED(cc::SavePng(bitmap,(fixtures/L"ai-preview.png").c_str())),"PNG export");DeleteObject(bitmap);
        auto unsupported=memory(Bytes{'n','o','p','e'});bitmap=nullptr;
        check(FAILED(cc::MakeThumbnail(unsupported.get(),256,&bitmap,&alpha)) && bitmap==nullptr,"unsupported file fallback");
        auto module=LoadLibraryW(argv[2]);check(module!=nullptr,"provider DLL load");
        using GetClass=HRESULT(__stdcall*)(REFCLSID,REFIID,void**);
        using CanUnload=HRESULT(__stdcall*)();
        auto getClass=reinterpret_cast<GetClass>(GetProcAddress(module,"DllGetClassObject"));
        auto canUnload=reinterpret_cast<CanUnload>(GetProcAddress(module,"DllCanUnloadNow"));
        check(getClass && canUnload,"COM exports");
        { winrt::com_ptr<IClassFactory> factory;winrt::check_hresult(getClass(cc::ProviderId,IID_PPV_ARGS(factory.put())));
          winrt::com_ptr<IThumbnailProvider> provider;winrt::check_hresult(factory->CreateInstance(nullptr,IID_PPV_ARGS(provider.put())));
          auto initialize=provider.as<IInitializeWithStream>();auto file=memory(psd(jpeg,1));
          winrt::check_hresult(initialize->Initialize(file.get(),STGM_READ));
          check(FAILED(initialize->Initialize(file.get(),STGM_READ)),"double initialization rejected");
          winrt::check_hresult(provider->GetThumbnail(128,&bitmap,&alpha));DeleteObject(bitmap);
          check(canUnload()==S_FALSE,"live COM object retains DLL"); }
        check(canUnload()==S_OK,"COM objects released");FreeLibrary(module);
        std::cout<<"PASS: PSD, PSB, legacy channels, malformed input, AI XMP/head/tail and PDF rendering, sizing, PNG export, COM lifecycle.\n";
        return 0;
    } catch (winrt::hresult_error const& e) { std::wcerr<<e.message().c_str()<<L"\n";return 1; }
      catch (std::exception const& e) { std::cerr<<e.what()<<"\n";return 1; }
}
