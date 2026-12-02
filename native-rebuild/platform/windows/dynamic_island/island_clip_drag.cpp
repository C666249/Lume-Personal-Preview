#include "platform/windows/dynamic_island/island_clip_drag.h"
#include <objbase.h>
#include <ole2.h>
#include <shlobj.h>
#include <shellapi.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

namespace lume::platform::windows {
namespace {
using Microsoft::WRL::ComPtr;
using Bytes=std::vector<unsigned char>;
struct TransferFile {
    std::filesystem::path path;
    bool keep=false;
    ~TransferFile(){if(!keep&&!path.empty()){std::error_code error;std::filesystem::remove(path,error);}}
};
bool OwnedName(const std::wstring& name){
    if(name.size()!=45||name.compare(0,5,L"clip-")||name.compare(41,4,L".png"))return false;
    for(std::size_t i=5;i<41;++i){const auto c=name[i];
        if(i==13||i==18||i==23||i==28){if(c!=L'-')return false;}
        else if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F')))return false;
    }return true;
}
void Collect(const std::filesystem::path& folder){
    std::error_code error;const auto cutoff=std::filesystem::file_time_type::clock::now()-std::chrono::hours(1);
    for(std::filesystem::directory_iterator it(folder,error),end;!error&&it!=end;it.increment(error)){
        if(!OwnedName(it->path().filename().wstring())||!std::filesystem::is_regular_file(it->symlink_status(error)))continue;
        if(it->last_write_time(error)<cutoff&&!error)std::filesystem::remove(it->path(),error);
        error.clear();
    }
}
std::shared_ptr<TransferFile> SaveImage(const Bytes& bytes,std::filesystem::path folder){
    if(folder.empty()){wchar_t temp[32768]{};const auto length=GetTempPathW(32768,temp);if(!length||length>=32768)return {};
        folder=std::filesystem::path(temp)/L"LumeClipboardDrag";}
    std::error_code error;std::filesystem::create_directories(folder,error);if(error)return {};
    const auto attributes=GetFileAttributesW(folder.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_REPARSE_POINT))return {};
    Collect(folder);
    GUID id{};wchar_t guid[40]{};if(FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,guid,40))return {};
    auto file=std::make_shared<TransferFile>();file->path=folder/(L"clip-"+std::wstring(guid+1,36)+L".png");
    HANDLE output=CreateFileW(file->path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
    if(output==INVALID_HANDLE_VALUE){file->path.clear();return {};}
    DWORD written=0;const bool ok=WriteFile(output,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();
    CloseHandle(output);return ok?file:nullptr;
}
Bytes Wide(const std::wstring& text){Bytes result((text.size()+1)*sizeof(wchar_t));std::memcpy(result.data(),text.data(),text.size()*sizeof(wchar_t));return result;}
Bytes FileList(const std::vector<std::wstring>& files){
    std::size_t units=1;for(const auto& file:files){if(file.empty()||file.size()>32760||file.find(L'\0')!=std::wstring::npos)return {};units+=file.size()+1;}
    if(files.empty()||files.size()>64)return {};
    Bytes result(sizeof(DROPFILES)+units*sizeof(wchar_t));DROPFILES header{};header.pFiles=sizeof(header);header.fWide=TRUE;
    std::memcpy(result.data(),&header,sizeof(header));auto* next=reinterpret_cast<wchar_t*>(result.data()+sizeof(header));
    for(const auto& file:files){std::memcpy(next,file.c_str(),(file.size()+1)*sizeof(wchar_t));next+=file.size()+1;}return result;
}
class ClipData final:public IDataObject {
public:
    std::vector<std::pair<CLIPFORMAT,Bytes>> formats;
    std::shared_ptr<TransferFile> file;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;if(id!=IID_IUnknown&&id!=IID_IDataObject)return E_NOINTERFACE;
        *out=static_cast<IDataObject*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++references_;}
    ULONG STDMETHODCALLTYPE Release() override{const auto left=--references_;if(!left)delete this;return left;}
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) override{
        if(!format)return E_POINTER;if(format->dwAspect!=DVASPECT_CONTENT)return DV_E_DVASPECT;
        if(format->lindex!=-1)return DV_E_LINDEX;if(!(format->tymed&TYMED_HGLOBAL))return DV_E_TYMED;
        return Find(format->cfFormat)==formats.end()?DV_E_FORMATETC:S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format,STGMEDIUM* medium) override{
        if(!medium)return E_POINTER;*medium={};const auto valid=QueryGetData(format);if(FAILED(valid))return valid;
        const auto& bytes=Find(format->cfFormat)->second;
        HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,bytes.size());if(!memory)return E_OUTOFMEMORY;
        void* out=GlobalLock(memory);if(!out){GlobalFree(memory);return E_OUTOFMEMORY;}
        std::memcpy(out,bytes.data(),bytes.size());GlobalUnlock(memory);
        medium->tymed=TYMED_HGLOBAL;medium->hGlobal=memory;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction,IEnumFORMATETC** out) override{
        if(!out)return E_POINTER;*out=nullptr;if(direction!=DATADIR_GET)return E_NOTIMPL;
        std::vector<FORMATETC> list;for(const auto& entry:formats)list.push_back({entry.first,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL});
        return SHCreateStdEnumFmtEtc(static_cast<UINT>(list.size()),list.data(),out);
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*,STGMEDIUM*) override{return DATA_E_FORMATETC;}
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*,FORMATETC* out) override{if(!out)return E_POINTER;out->ptd=nullptr;return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*,STGMEDIUM*,BOOL) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*,DWORD,IAdviseSink*,DWORD*) override{return OLE_E_ADVISENOTSUPPORTED;}
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override{return OLE_E_ADVISENOTSUPPORTED;}
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override{return OLE_E_ADVISENOTSUPPORTED;}
private:
    std::vector<std::pair<CLIPFORMAT,Bytes>>::iterator Find(CLIPFORMAT format){return std::find_if(formats.begin(),formats.end(),[format](const auto& entry){return entry.first==format;});}
    std::atomic<ULONG> references_{1};
};
bool NativeEdit(HWND window){
    wchar_t name[80]{};if(!window||!IsWindowEnabled(window)||!GetClassNameW(window,name,80))return false;
    const bool edit=!_wcsicmp(name,L"Edit")||!_wcsnicmp(name,L"RichEdit",8);
    return edit&&!(GetWindowLongPtrW(window,GWL_STYLE)&ES_READONLY);
}
bool Editable(IUIAutomationElement* element){
    CONTROLTYPEID type=0;BOOL enabled=FALSE,focusable=FALSE,offscreen=TRUE;
    if(FAILED(element->get_CurrentControlType(&type))||(type!=UIA_EditControlTypeId&&type!=UIA_DocumentControlTypeId)||
       FAILED(element->get_CurrentIsEnabled(&enabled))||!enabled||FAILED(element->get_CurrentIsKeyboardFocusable(&focusable))||!focusable||
       FAILED(element->get_CurrentIsOffscreen(&offscreen))||offscreen)return false;
    ComPtr<IUIAutomationValuePattern> value;BOOL readonly=TRUE;
    if(SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId,IID_PPV_ARGS(&value))))
        return SUCCEEDED(value->get_CurrentIsReadOnly(&readonly))&&!readonly;
    ComPtr<IUIAutomationTextPattern> text;ComPtr<IUIAutomationTextRange> range;
    if(FAILED(element->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&text)))||FAILED(text->get_DocumentRange(&range)))return false;
    VARIANT attribute{};VariantInit(&attribute);const auto result=range->GetAttributeValue(UIA_IsReadOnlyAttributeId,&attribute);
    const bool writable=SUCCEEDED(result)&&attribute.vt==VT_BOOL&&attribute.boolVal==VARIANT_FALSE;VariantClear(&attribute);return writable;
}
class DropSource final:public IDropSource {
public:
    explicit DropSource(HWND value):source(value){}
    HWND source;bool released=false;POINT point{};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{
        if(!out)return E_POINTER;*out=nullptr;if(id!=IID_IUnknown&&id!=IID_IDropSource)return E_NOINTERFACE;
        *out=static_cast<IDropSource*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++references_;}
    ULONG STDMETHODCALLTYPE Release() override{return --references_;}
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape,DWORD keys) override{
        if(escape||!IsWindow(source)||!IsWindowVisible(source))return DRAGDROP_S_CANCEL;
        if(keys&MK_LBUTTON)return S_OK;
        if(!GetCursorPos(&point))return DRAGDROP_S_CANCEL;
        const auto root=GetAncestor(WindowFromPoint(point),GA_ROOT);
        wchar_t ownClass[96]{},targetClass[96]{};DWORD ownPid=0,targetPid=0;
        GetWindowThreadProcessId(source,&ownPid);GetWindowThreadProcessId(root,&targetPid);
        if(root==source||(ownPid==targetPid&&GetClassNameW(source,ownClass,96)&&GetClassNameW(root,targetClass,96)&&
                          !wcscmp(ownClass,targetClass)))return DRAGDROP_S_CANCEL;
        released=true;return DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD effect) override{
        POINT at{};if(effect==DROPEFFECT_NONE&&GetCursorPos(&at)&&NativeEdit(WindowFromPoint(at))){SetCursor(LoadCursorW(nullptr,IDC_HAND));return S_OK;}
        return DRAGDROP_S_USEDEFAULTCURSORS;
    }
private:
    ULONG references_=1;
};
}
struct IslandClipDragPayload::Impl {ComPtr<ClipData> data;};
IslandClipDragPayload::IslandClipDragPayload(const IslandClip& clip,std::filesystem::path folder):impl_(std::make_unique<Impl>()){
    ComPtr<ClipData> data;data.Attach(new ClipData);
    if(clip.kind==IslandClip::Kind::Text){
        if(clip.text.empty()||clip.text.size()>IslandTextLimit||clip.text.find(L'\0')!=std::wstring::npos)return;
        data->formats.push_back({static_cast<CLIPFORMAT>(CF_UNICODETEXT),Wide(clip.text)});
    }else{
        std::vector<std::wstring> files=clip.files;
        if(clip.kind==IslandClip::Kind::Image){
            IslandClip snapshot;snapshot.kind=IslandClip::Kind::Image;snapshot.imageType=clip.imageType;snapshot.image=clip.ImageData();
            auto png=EncodeIslandClipPng(snapshot);if(png.empty())return;
            data->file=SaveImage(png,std::move(folder));if(!data->file)return;files={data->file->path.wstring()};
            data->formats.push_back({static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"PNG")),std::move(png)});
            if(clip.imageType!=IslandClip::ImageType::Png)data->formats.push_back({static_cast<CLIPFORMAT>(clip.imageType==IslandClip::ImageType::Dib?CF_DIB:CF_DIBV5),std::move(snapshot.image)});
        }else if(std::any_of(files.begin(),files.end(),[](const auto& file){return GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES;}))return;
        auto drop=FileList(files);if(drop.empty())return;data->formats.push_back({static_cast<CLIPFORMAT>(CF_HDROP),std::move(drop)});
        const DWORD effect=DROPEFFECT_COPY;Bytes bytes(sizeof(effect));std::memcpy(bytes.data(),&effect,sizeof(effect));
        data->formats.push_back({static_cast<CLIPFORMAT>(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT)),std::move(bytes)});
    }
    impl_->data=std::move(data);
}
IslandClipDragPayload::~IslandClipDragPayload()=default;
IDataObject* IslandClipDragPayload::Data()const noexcept{return impl_->data.Get();}
std::filesystem::path IslandClipDragPayload::ImageFile()const{return impl_->data&&impl_->data->file?impl_->data->file->path:std::filesystem::path{};}
void IslandClipDragPayload::RetainImage()noexcept{if(impl_->data&&impl_->data->file)impl_->data->file->keep=true;}
bool PasteIslandClipIntoNativeEdit(HWND window,const std::function<bool()>& copy){
    if(!NativeEdit(window)||!copy||!copy())return false;
    SetForegroundWindow(GetAncestor(window,GA_ROOT));DWORD_PTR result=0;
    return SendMessageTimeoutW(window,WM_PASTE,0,0,SMTO_BLOCK|SMTO_ABORTIFHUNG,250,&result)!=0;
}
bool PasteIslandClipAt(HWND source,POINT point,const std::function<bool()>& copy){
    if(!IsWindow(source))return false;
    const HWND window=WindowFromPoint(point),root=GetAncestor(window,GA_ROOT);
    if(!window||!root||root==source||!IsWindowVisible(window)||!IsWindowEnabled(window)||!copy)return false;
    if(NativeEdit(window))return PasteIslandClipIntoNativeEdit(window,copy);
    // Custom browser/chat editors: inspect only editability, never field text.
    ComPtr<IUIAutomation2> automation;
    if(FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation))))return false;
    automation->put_ConnectionTimeout(200);automation->put_TransactionTimeout(200);
    ComPtr<IUIAutomationElement> element;
    if(FAILED(automation->ElementFromPoint(point,&element)))return false;
    ComPtr<IUIAutomationTreeWalker> walker;automation->get_ControlViewWalker(&walker);
    bool writable=false;
    for(unsigned depth=0;element&&depth<4;++depth){
        CONTROLTYPEID type=0;if(FAILED(element->get_CurrentControlType(&type)))return false;
        if(type==UIA_EditControlTypeId||type==UIA_DocumentControlTypeId){writable=Editable(element.Get());break;}
        if(type==UIA_WindowControlTypeId||!walker)break;
        ComPtr<IUIAutomationElement> parent;if(FAILED(walker->GetParentElement(element.Get(),&parent)))break;element=std::move(parent);
    }
    if(!writable)return false;
    int targetPid=0;DWORD windowPid=0;GetWindowThreadProcessId(root,&windowPid);
    if(FAILED(element->get_CurrentProcessId(&targetPid))||targetPid!=static_cast<int>(windowPid))return false;
    for(const int key:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})if(GetAsyncKeyState(key)&0x8000)return false;
    if(!SetForegroundWindow(root)||FAILED(element->SetFocus())||GetAncestor(GetForegroundWindow(),GA_ROOT)!=root)return false;
    ComPtr<IUIAutomationElement> focused;BOOL same=FALSE;
    if(FAILED(automation->GetFocusedElement(&focused))||FAILED(automation->CompareElements(element.Get(),focused.Get(),&same))||!same||!copy())return false;
    if(GetAncestor(GetForegroundWindow(),GA_ROOT)!=root)return false;
    focused.Reset();same=FALSE;
    if(FAILED(automation->GetFocusedElement(&focused))||FAILED(automation->CompareElements(element.Get(),focused.Get(),&same))||!same)return false;
    for(const int key:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})if(GetAsyncKeyState(key)&0x8000)return false;
    INPUT input[4]{};for(auto& key:input)key.type=INPUT_KEYBOARD;
    input[0].ki.wVk=VK_CONTROL;input[1].ki.wVk='V';input[2].ki.wVk='V';input[2].ki.dwFlags=KEYEVENTF_KEYUP;
    input[3].ki.wVk=VK_CONTROL;input[3].ki.dwFlags=KEYEVENTF_KEYUP;
    if(SendInput(4,input,sizeof(INPUT))==4)return true;
    INPUT release[2]{input[2],input[3]};SendInput(2,release,sizeof(INPUT));return false;
}
IslandClipDragResult DragIslandClipboard(HWND source,const IslandClip& clip,const std::function<bool()>& copy){
    const HRESULT ole=OleInitialize(nullptr);if(FAILED(ole))return {};
    struct OleLease{~OleLease(){OleUninitialize();}}lease;
    IslandClipDragPayload payload(clip);if(!payload.Data())return {};
    DropSource drop(source);DWORD effect=DROPEFFECT_NONE;
    const auto result=DoDragDrop(payload.Data(),&drop,DROPEFFECT_COPY,&effect);
    if(result==DRAGDROP_S_DROP&&(effect&DROPEFFECT_COPY)){
        payload.RetainImage();if(copy)copy();return {true,false};
    }
    if(SUCCEEDED(result)&&drop.released&&IsWindow(source)&&PasteIslandClipAt(source,drop.point,copy))return {true,true};
    return {};
}
}
