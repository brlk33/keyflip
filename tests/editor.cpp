#define KEYFLIP_TEST
#include <cstdio>
// Runs in the isolated Windows runner against a test-owned Win32 Edit.
#include "../windows/main.cpp"
static void pump(int ms){
 ULONGLONG until=GetTickCount64()+ms; MSG msg;
 while(GetTickCount64()<until){
  while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
  Sleep(5);
 }
}
struct TestGesture{ HWND target; unsigned snapshot; };
static DWORD WINAPI runEdit(LPVOID request){
 CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 const auto &gesture=*static_cast<const TestGesture *>(request);
 bool ok=change(gesture.target,gesture.snapshot);
 CoUninitialize();return ok;
}
static WNDPROC originalEditProc;
static HWND focusOnSelect;
static bool mutateOnSelect,ignoreReplace;
static LRESULT CALLBACK moveFocusOnSelect(HWND field,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==EM_REPLACESEL&&ignoreReplace)return 0;
 const auto result=CallWindowProcW(originalEditProc,field,msg,wp,lp);
 if(msg==EM_SETSEL&&mutateOnSelect){
  mutateOnSelect=false;
  SetWindowTextW(field,L"abcdef");
  SendMessageW(field,EM_SETSEL,0,6);
 }
 if(msg==EM_SETSEL&&focusOnSelect){
  HWND next=focusOnSelect;
  focusOnSelect=nullptr;
  SetFocus(next);
 }
 return result;
}
static bool checkIconAssets(){
 HMODULE app=LoadLibraryExW(L"out\\KeyFlip.exe",nullptr,LOAD_LIBRARY_AS_DATAFILE);
 if(!app)return false;
 bool ok=true;
 for(int resource=1;resource<=5;++resource){
  for(int size:{16,20,24,32,48}){
   auto icon=(HICON)LoadImageW(app,MAKEINTRESOURCEW(resource),IMAGE_ICON,size,size,0);
   ICONINFO info{};
   BITMAP bitmap{};
   bool valid=icon&&GetIconInfo(icon,&info)&&info.hbmColor&&
       GetObjectW(info.hbmColor,sizeof(bitmap),&bitmap)&&
       bitmap.bmWidth==size&&bitmap.bmHeight==size;
   if(info.hbmMask)DeleteObject(info.hbmMask);
   if(info.hbmColor)DeleteObject(info.hbmColor);
   if(icon)DestroyIcon(icon);
   ok&=valid;
  }
 }
 FreeLibrary(app);
 return ok;
}
static bool checkDelayedSelection(){
 using S=SelectionState;
 int reads=0,waits=0;
 auto state=settleSelection([&]{return ++reads<4?S::originalCaret:S::requestedRange;},[&]{++waits;});
 if(state!=S::requestedRange||reads!=4||waits!=3)return false;
 reads=waits=0;
 state=settleSelection([&]{return ++reads<2?S::originalCaret:S::invalid;},[&]{++waits;});
 if(state!=S::invalid||reads!=2||waits!=1)return false;
 reads=waits=0;
 state=settleSelection([&]{++reads;return S::originalCaret;},[&]{++waits;});
 return state==S::originalCaret&&reads==9&&waits==8;
}
static bool clipboardText(HWND owner,const wchar_t *write,std::wstring *read){
 if(!OpenClipboard(owner))return false;
 bool ok=false;
 if(write){
    auto h=GlobalAlloc(GMEM_MOVEABLE,(wcslen(write)+1)*sizeof(wchar_t));
    if(h){
       if(auto p=GlobalLock(h)){
          std::memcpy(p,write,(wcslen(write)+1)*sizeof(wchar_t));GlobalUnlock(h);
          if(EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,h)){ok=true;h=nullptr;}
       }
       if(h)GlobalFree(h);
    }
 }else{
    auto h=GetClipboardData(CF_UNICODETEXT);
    if(auto p=h?static_cast<const wchar_t*>(GlobalLock(h)):nullptr){
       *read=p;GlobalUnlock(h);ok=true;
    }
 }
 CloseClipboard();return ok;
}
static bool checkClipboard(HWND owner){
 std::wstring text;
 if(!clipboardText(owner,L"before",nullptr)){puts("clipboard: seed failed");return false;}
 {
    BatchClipboard staged(owner);
    if(!staged.set(L"temporary",[]{return true;})){puts("clipboard: stage failed");return false;}
    if(!clipboardText(owner,nullptr,&text)||text!=L"temporary"){puts("clipboard: staged read failed");return false;}
 }
 if(!clipboardText(owner,nullptr,&text)||text!=L"before"){puts("clipboard: restore failed");return false;}
 {
    BatchClipboard staged(owner);
    if(staged.set(L"never",[]{return false;})||!clipboardText(owner,nullptr,&text)||text!=L"before"){puts("clipboard: stale guard failed");return false;}
 }
 {
    BatchClipboard staged(owner);
    if(!staged.set(L"temporary",[]{return true;})||!clipboardText(owner,L"user copied",nullptr)){puts("clipboard: concurrent copy setup failed");return false;}
 }
 if(!clipboardText(owner,nullptr,&text)||text!=L"user copied"){puts("clipboard: concurrent copy was lost");return false;}
 if(!clipboardText(owner,L"before",nullptr))return false;
 {
    BatchClipboard staged(owner);
    if(!staged.capture()||!clipboardText(owner,L"new copy",nullptr)||
       staged.set(L"never",[]{return true;})||
       !clipboardText(owner,nullptr,&text)||text!=L"new copy"){
       puts("clipboard: copy during target selection was not respected");return false;
    }
 }
 return true;
}
int main(){
 if(!checkDelayedSelection())return 35;
 if(!checkIconAssets()){puts("Cannot decode bundled icon resources");return 12;}
 HWND w=CreateWindowExW(0,L"STATIC",L"KeyFlip test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,20,20,500,130,nullptr,nullptr,nullptr,nullptr);
 window=w;
 if(!checkClipboard(w)){puts("Clipboard rollback test failed");return 36;}
 HWND e=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,10,10,450,50,w,nullptr,nullptr,nullptr);
 SetForegroundWindow(w); SetFocus(e);pump(300);
 if(GetForegroundWindow()!=w||GetFocus()!=e){puts("No desktop focus");return 2;}
 auto check=[&](const wchar_t *expected,unsigned snapshot,bool shouldChange=true){
   TestGesture gesture{w,snapshot};
   HANDLE t=CreateThread(nullptr,0,runEdit,&gesture,0,nullptr);
   if(!t)return false;
   while(WaitForSingleObject(t,0)==WAIT_TIMEOUT)pump(20);
   DWORD ok=0;GetExitCodeThread(t,&ok);CloseHandle(t);pump(250);
   wchar_t text[200]{};GetWindowTextW(e,text,200);
   printf("change %lu length %zu expected %zu\n",ok,wcslen(text),wcslen(expected));return (ok!=0)==shouldChange&&std::wstring(text)==expected;
 };
 SetWindowTextW(e,L"test zqwf сдщгв");SendMessageW(e,EM_SETSEL,15,15);pump(80);
 if(!check(L"test яйца cloud",generation.load()))return 3;
 if(!check(L"test zqwf сдщгв",generation.load()))return 4;
 SetWindowTextW(e,L"xx ghbdtn vbh zz");SendMessageW(e,EM_SETSEL,3,13);pump(80);
 if(!check(L"xx привет мир zz",generation.load()))return 5;
 const std::wstring mixed=L"и потом j,yjdb yf нашем сайте и dtplt!";
 SetWindowTextW(e,mixed.c_str());SendMessageW(e,EM_SETSEL,mixed.size(),mixed.size());pump(80);
 if(!check(L"и потом обнови на нашем сайте и везде!",generation.load()))return 6;
 DWORD start=0,end=0;SendMessageW(e,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
 if(start!=end||end!=mixed.size())return 7;
 if(!check(mixed.c_str(),generation.load()))return 8;
 // Reproduce a delayed request on an isolated editor. A fresh request
 // still works afterwards, even when the editor and caret have not moved.
 const auto stale=generation.load();
 ++generation;
 SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);
 if(!check(L"ghbdtn",stale,false))return 9;
 if(!check(L"привет",generation.load()))return 10;
 // Simulate an editor changing focus during KeyFlip's native selection,
 // while its top-level window and keyboard generation remain unchanged.
 HWND other=CreateWindowExW(0,L"EDIT",L"untouched",WS_CHILD|WS_VISIBLE,10,60,450,28,w,nullptr,nullptr,nullptr);
 if(!other)return 13;
 SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);
 originalEditProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(e,GWLP_WNDPROC,
    reinterpret_cast<LONG_PTR>(moveFocusOnSelect)));
 if(!originalEditProc)return 14;
 focusOnSelect=other;
 if(!check(L"ghbdtn",generation.load(),false)||GetFocus()!=other||focusOnSelect)return 15;
 wchar_t otherText[20]{};
 GetWindowTextW(other,otherText,20);
 if(std::wstring_view(otherText)!=L"untouched")return 16;
 SetFocus(e);
 SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);
 mutateOnSelect=true;
 if(!check(L"abcdef",++generation,false)||mutateOnSelect)return 17;
 SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);
 ignoreReplace=true;
 if(!check(L"ghbdtn",++generation,false))return 18;
 ignoreReplace=false;
 SendMessageW(e,EM_SETPASSWORDCHAR,L'*',0);
 if(!check(L"ghbdtn",++generation,false))return 19;
 SendMessageW(e,EM_SETPASSWORDCHAR,0,0);
 SetWindowTextW(e,L"prefix Z!  tail");SendMessageW(e,EM_SETSEL,11,11);
 if(!check(L"prefix Я!  tail",++generation))return 29;
 SendMessageW(e,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
 if(start!=11||end!=11)return 30;
 if(!check(L"prefix Z!  tail",generation.load()))return 31;
 puts("classic: explicit caret gesture, undo, stale text, rejected write and password checks passed");
 // RichEdit uses UI Automation instead of the classic EDIT path.
 if(!LoadLibraryW(L"Msftedit.dll"))return 20;
 e=CreateWindowExW(0,L"RICHEDIT50W",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,10,10,450,50,w,nullptr,nullptr,nullptr);
 if(!e)return 21;
 SetFocus(e);SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);pump(250);
 if(!check(L"привет",++generation))return 22;
 if(!check(L"ghbdtn",generation.load()))return 23;
 SendMessageW(e,EM_SETSEL,0,6);
 if(!check(L"привет",++generation))return 24;
 SetWindowTextW(e,mixed.c_str());SendMessageW(e,EM_SETSEL,mixed.size(),mixed.size());
 if(!check(L"и потом обнови на нашем сайте и везде!",++generation))return 25;
 SetWindowTextW(e,L"ghbdtn");SendMessageW(e,EM_SETSEL,6,6);
 if(!check(L"ghbdtn",generation.load()-1,false))return 26;
 SendMessageW(e,EM_SETPASSWORDCHAR,L'*',0);
 if(!(GetWindowLongPtrW(e,GWL_STYLE)&ES_PASSWORD)&&!SendMessageW(e,EM_GETPASSWORDCHAR,0,0))return 28;
 if(!check(L"ghbdtn",++generation,false))return 27;
 SendMessageW(e,EM_SETPASSWORDCHAR,0,0);
 SetWindowTextW(e,L"prefix Z!  tail");SendMessageW(e,EM_SETSEL,11,11);pump(80);
 if(!check(L"prefix Я!  tail",++generation))return 32;
 SendMessageW(e,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
 if(start!=11||end!=11)return 33;
 if(!check(L"prefix Z!  tail",generation.load()))return 34;
 puts("UIA: RichEdit explicit caret gesture, undo, selection, mixed, stale and password passed");
 DestroyWindow(w);return 0;
}
