#pragma once
#include <cstring>

// Never use Unicode key replay. Stage one Unicode paste, with a reversible
// snapshot of ordinary clipboard formats; refuse formats we cannot preserve.
class BatchClipboard {
 HWND owner;
 UINT marker=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
 DWORD staged=0,source=0;
 HWND sourceOwner=nullptr;
 bool active=false,captured=false;
 struct Item { UINT format; HANDLE data; };
 std::vector<Item> saved;
 static HGLOBAL bytes(const void *src,SIZE_T length) {
    auto h=GlobalAlloc(GMEM_MOVEABLE,length);
    if(!h)return nullptr;
    auto p=GlobalLock(h);
    if(!p){GlobalFree(h);return nullptr;}
    std::memcpy(p,src,length);GlobalUnlock(h);return h;
 }
 static void freeItem(Item &i){
    if(!i.data)return;
    if(i.format==CF_BITMAP)DeleteObject(i.data);
    else GlobalFree(i.data);
    i.data=nullptr;
 }
 bool open(){
    for(int i=0;i<8;++i){
       if(OpenClipboard(owner))return true;
       Sleep(5);
    }
    return false;
 }
 static bool plain(UINT f) {
    if(f==CF_TEXT||f==CF_OEMTEXT||f==CF_UNICODETEXT||f==CF_LOCALE||
       f==CF_DIB||f==CF_DIBV5||f==CF_HDROP)return true;
    wchar_t name[96]{};
    if(!GetClipboardFormatNameW(f,name,96))return false;
    for(auto allowed:{L"HTML Format",L"Rich Text Format",L"PNG",L"Preferred DropEffect",
                     L"ExcludeClipboardContentFromMonitorProcessing",L"CanIncludeInClipboardHistory",
                     L"CanUploadToCloudClipboard"})
       if(!lstrcmpW(name,allowed))return true;
    return false;
 }
 void restoreOpen() {
    if(!EmptyClipboard())return;
    if(!saved.empty()&&marker){
       DWORD value=0;
       auto excluded=bytes(&value,sizeof value);
       if(excluded&&!SetClipboardData(marker,excluded))GlobalFree(excluded);
    }
    for(auto &item:saved){
       if(SetClipboardData(item.format,item.data))item.data=nullptr;
    }
 }
public:
 explicit BatchClipboard(HWND w):owner(w){}
 BatchClipboard(const BatchClipboard&)=delete;
 BatchClipboard& operator=(const BatchClipboard&)=delete;
 ~BatchClipboard(){
    restore();
    for(auto &item:saved)freeItem(item);
 }
 bool capture() {
    if(captured)return true;
    if(!owner||!marker||!open())return false;
    bool ok=true;
    SIZE_T left=128u*1024u*1024u;
    std::vector<UINT> formats;
    for(UINT f=0;;){
       SetLastError(ERROR_SUCCESS);
       f=EnumClipboardFormats(f);
       if(!f){if(GetLastError()!=ERROR_SUCCESS)ok=false;break;}
       formats.push_back(f);
    }
    for(auto f:formats){
       if(!ok||(f!=CF_BITMAP&&!plain(f))){ok=false;break;}
       auto data=GetClipboardData(f);
       if(f==CF_BITMAP){
          BITMAP bm{};
          if(!data||GetObjectW(data,sizeof bm,&bm)!=sizeof bm||
             bm.bmWidth<=0||bm.bmHeight<=0||
             uint64_t(bm.bmWidth)*uint64_t(bm.bmHeight)>left/4){
             ok=false;break;
          }
          HANDLE copy=CopyImage(data,IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION);
          if(!copy){ok=false;break;}
          saved.push_back({f,copy});left-=size_t(bm.bmWidth)*size_t(bm.bmHeight)*4;
          continue;
       }
       const SIZE_T len=data?GlobalSize(data):0;
       auto p=len&&len<=left?GlobalLock(data):nullptr;
       if(!p){ok=false;break;}
       auto copy=bytes(p,len);GlobalUnlock(data);
       if(!copy){ok=false;break;}
       saved.push_back({f,copy});left-=len;
    }
    sourceOwner=GetClipboardOwner();
    source=GetClipboardSequenceNumber();
    CloseClipboard();
    if(!ok){for(auto &item:saved)freeItem(item);saved.clear();}
    return captured=ok;
 }
 template<class Ready> bool set(const std::wstring &s,Ready ready) {
    if(s.find(L'\0')!=std::wstring::npos||!capture()||!open())return false;
    if(GetClipboardOwner()!=sourceOwner||GetClipboardSequenceNumber()!=source){
       CloseClipboard();return false;
    }
    DWORD value=0;
    HGLOBAL excluded=bytes(&value,sizeof value);
    HGLOBAL payload=bytes(s.c_str(),(s.size()+1)*sizeof(wchar_t));
    if(excluded&&payload&&ready()&&EmptyClipboard()){
       if(SetClipboardData(marker,excluded)){
          excluded=nullptr;
          if(SetClipboardData(CF_UNICODETEXT,payload)){
             payload=nullptr;active=true;
          }
       }
       if(!active)restoreOpen();
    }
    if(excluded)GlobalFree(excluded);
    if(payload)GlobalFree(payload);
    CloseClipboard();
    // Closing publishes Windows' synthesized text formats too, so capture
    // the sequence only after the clipboard has been closed.
    if(active)staged=GetClipboardSequenceNumber();
    return active;
 }
 void restore(){
    if(!active)return;
    for(int i=0;i<30;++i){
       if(OpenClipboard(owner)){
          if(GetClipboardOwner()==owner&&GetClipboardSequenceNumber()==staged)restoreOpen();
          CloseClipboard();active=false;return;
       }
       Sleep(5);
    }
 }
};
static bool sendOnePaste(){
 INPUT keys[4]{};
 for(auto &key:keys)key.type=INPUT_KEYBOARD;
 keys[0].ki.wVk=keys[3].ki.wVk=VK_CONTROL;
 keys[1].ki.wVk=keys[2].ki.wVk='V';
 keys[2].ki.dwFlags=keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
 UINT sent=SendInput(4,keys,sizeof(INPUT));
 if(sent>0&&sent<4)SendInput(2,keys+2,sizeof(INPUT));
 return sent==4;
}
