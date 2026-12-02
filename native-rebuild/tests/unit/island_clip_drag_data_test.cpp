#include "platform/windows/dynamic_island/island_clip_drag.h"
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <chrono>
using namespace lume::platform::windows;
void Check(bool value,const char* why){if(!value){std::cerr<<why<<'\n';std::exit(1);}}
std::vector<unsigned char> Read(IDataObject* data,UINT format){
    FORMATETC f{static_cast<CLIPFORMAT>(format),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM medium{};
    Check(data->GetData(&f,&medium)==S_OK,"offered format has owned transfer data");
    auto* bytes=static_cast<unsigned char*>(GlobalLock(medium.hGlobal));Check(bytes!=nullptr,"lock transfer");
    std::vector<unsigned char> result(bytes,bytes+GlobalSize(medium.hGlobal));GlobalUnlock(medium.hGlobal);ReleaseStgMedium(&medium);return result;
}
int main(){
    Check(SUCCEEDED(OleInitialize(nullptr)),"OLE init");
    const auto root=std::filesystem::temp_directory_path()/(L"LumeDragDataTest-"+std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(root);
    IslandClip text;text.text=L"第一行\r\nsecond line 🌙";
    {
        IslandClipDragPayload payload(text,root);Check(payload.Data()!=nullptr,"text drag prepared");
        const auto bytes=Read(payload.Data(),CF_UNICODETEXT);
        Check(std::wstring(reinterpret_cast<const wchar_t*>(bytes.data()))==text.text,"Unicode and hard line breaks remain intact");
        auto second=Read(payload.Data(),CF_UNICODETEXT);Check(second==bytes,"multiple target reads have independent ownership");
        FORMATETC invalid{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTREAM};
        Check(payload.Data()->QueryGetData(&invalid)==DV_E_TYMED,"unsupported medium is rejected");
        invalid.tymed=TYMED_HGLOBAL;invalid.lindex=0;Check(FAILED(payload.Data()->QueryGetData(&invalid)),"unsupported index rejected");
        IEnumFORMATETC* formats=nullptr;Check(payload.Data()->EnumFormatEtc(DATADIR_GET,&formats)==S_OK,"target can enumerate formats");formats->Release();
        Check(payload.ImageFile().empty(),"text makes no temporary image");
    }
    IslandClip image;image.kind=IslandClip::Kind::Image;image.imageType=IslandClip::ImageType::Dib;
    BITMAPINFOHEADER header{};header.biSize=sizeof(header);header.biWidth=3;header.biHeight=-2;
    header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
    image.image.resize(sizeof(header)+24);std::memcpy(image.image.data(),&header,sizeof(header));
    const unsigned pixel=0xff2fa9d5;for(unsigned i=sizeof(header);i<image.image.size();i+=4)std::memcpy(image.image.data()+i,&pixel,4);
    std::filesystem::path exported;
    const auto stale=root/L"clip-00000000-0000-0000-0000-000000000000.png",unrelated=root/L"unrelated.txt";
    {std::ofstream out(stale);out<<"expired fixture";}{std::ofstream out(unrelated);out<<"keep";}
    std::filesystem::last_write_time(stale,std::filesystem::file_time_type::clock::now()-std::chrono::hours(2));
    {
        IslandClipDragPayload payload(image,root);Check(payload.Data()!=nullptr,"screenshot drag prepared");
        const auto png=Read(payload.Data(),RegisterClipboardFormatW(L"PNG"));
        Check(png.size()>8&&png[0]==137&&png[1]=='P'&&png[2]=='N'&&png[3]=='G',"valid original-image PNG offered");
        Check(Read(payload.Data(),CF_DIB)==image.image,"native DIB bytes preserved");
        auto drop=Read(payload.Data(),CF_HDROP);auto* h=reinterpret_cast<const DROPFILES*>(drop.data());
        exported=std::wstring(reinterpret_cast<const wchar_t*>(drop.data()+h->pFiles));
        Check(!std::filesystem::exists(stale)&&std::filesystem::exists(unrelated),"expiry cleanup touches only old owned export images");
        Check(exported==payload.ImageFile()&&std::filesystem::exists(exported),"chat clients can obtain a real image file");
        IslandClip pngClip;pngClip.kind=IslandClip::Kind::Image;pngClip.imageType=IslandClip::ImageType::Png;pngClip.image=png;
        const auto decoded=DecodeIslandClipPreview(pngClip,100,100);
        Check(decoded.width==3&&decoded.height==2,"export uses the original resolution");
        Check(decoded.bitmap&&!decoded.bitmap->pixels.empty()&&decoded.bitmap->pixels.front()==pixel,"PNG transfer preserves original pixel color");
    }
    Check(!std::filesystem::exists(exported),"canceled export removes its temporary image");
    {
        IslandClipDragPayload payload(image,root);exported=payload.ImageFile();payload.RetainImage();
    }
    Check(std::filesystem::exists(exported),"successful image drop keeps its file for asynchronous chat clients");
    std::filesystem::remove(exported);std::filesystem::remove(unrelated);
    IslandClip broken=image;broken.image.resize(3);
    Check(!IslandClipDragPayload(broken,root).Data(),"corrupt screenshot cannot start a drag");
    const auto file=root/L"source.txt";{std::ofstream out(file);out<<"fixture";}
    IslandClip files;files.kind=IslandClip::Kind::Files;files.files={file.wstring()};files.effect=DROPEFFECT_MOVE;
    {IslandClipDragPayload payload(files,root);Check(payload.Data()!=nullptr,"files can be dragged from history");
     const auto effect=Read(payload.Data(),RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT));DWORD value=0;std::memcpy(&value,effect.data(),sizeof(value));
     Check(value==DROPEFFECT_COPY,"cut history entries export copies and never move originals");}
    Check(std::filesystem::exists(file),"drag never deletes the original file");
    std::filesystem::remove(file);std::filesystem::remove(root);OleUninitialize();
    std::cout<<"Clipboard transfer format regressions passed\n";
}
