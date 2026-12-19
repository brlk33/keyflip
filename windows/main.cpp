#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <vector>
#include <atomic>
#include "../smart.h"
using Microsoft::WRL::ComPtr;
static HWND window;
static NOTIFYICONDATAW tray{};
static HHOOK keyboard;
static flip::Gesture taps;
static flip::Recent recent;
static bool paused, dark, hover;
static std::atomic<bool> busy{false};
static UINT restartMsg;
static ULONGLONG animation;
static int dpi=96;
static int px(int n){return MulDiv(n,dpi,96);}
static const UINT toggle=WM_APP+1,done=WM_APP+2,iconMsg=WM_APP+3;
static bool same(HWND w){return w==GetForegroundWindow() && !(GetAsyncKeyState(VK_CONTROL)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000) && !(GetAsyncKeyState(VK_SHIFT)&0x8000);}
static bool readRange(IUIAutomationTextRange *range,std::wstring &s){
 BSTR text=nullptr;
 if(FAILED(range->GetText(int(flip::limit+1),&text)))return false;
 if(text){s.assign(text,SysStringLen(text));SysFreeString(text);}
 return s.size()<=flip::limit;
}
static bool change(HWND target){
 ComPtr<IUIAutomation> ui;
 if(FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui))))return false;
 ComPtr<IUIAutomationElement> field;
 BOOL secret=TRUE,focused=FALSE;
 if(FAILED(ui->GetFocusedElement(&field))||!field||FAILED(field->get_CurrentIsPassword(&secret))||secret)return false;
 ComPtr<IUIAutomationTextPattern> pattern;
 if(FAILED(field->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&pattern)))||!pattern)return false;
 ComPtr<IUIAutomationTextRangeArray> ranges;
 int n=0;
 if(FAILED(pattern->GetSelection(&ranges))||!ranges||FAILED(ranges->get_Length(&n))||n!=1)return false;
 ComPtr<IUIAutomationTextRange> range;
 if(FAILED(ranges->GetElement(0,&range))||!range)return false;
 int diff=0;
 if(FAILED(range->CompareEndpoints(TextPatternRangeEndpoint_Start,range.Get(),TextPatternRangeEndpoint_End,&diff)))return false;
 std::wstring s;
 flip::Edit edit;
 if(!diff){
    int moved=0;
    if(FAILED(range->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-129,&moved))||!moved)return false;
    if(!readRange(range.Get(),s))return false;
    edit=recent.plan((uintptr_t)target,s,GetTickCount64());
    if(!edit.length||edit.length>128)return false;
    auto first=s.size()-edit.length;
    auto length=int(edit.length);
    if(FAILED(range->MoveEndpointByRange(TextPatternRangeEndpoint_Start,range.Get(),TextPatternRangeEndpoint_End)))return false;
    if(FAILED(range->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-length,&moved))||moved!=-length)return false;
    std::wstring check;
    if(!readRange(range.Get(),check)||check!=s.substr(first))return false;
    s.swap(check);
 }else if(!readRange(range.Get(),s))return false;
 auto out=diff?flip::convert(s):edit.output;
 if(out==s||!same(target)||FAILED(field->get_CurrentHasKeyboardFocus(&focused))||!focused)return false;
 std::vector<INPUT> events;
 for(size_t i=0;i<out.size();++i){
    WCHAR c=out[i];
    if(c=='\r'&&i+1<out.size()&&out[i+1]=='\n')++i;
    if(c=='\n')c='\r';
    for(int up=0;up<2;++up){
      INPUT ev{};ev.type=INPUT_KEYBOARD;ev.ki.wScan=c;
      ev.ki.dwFlags=KEYEVENTF_UNICODE|(up?KEYEVENTF_KEYUP:0);
      events.push_back(ev);
    }
 }
 if(!diff&&FAILED(range->Select()))return false;
 if(!same(target)||FAILED(field->get_CurrentHasKeyboardFocus(&focused))||!focused)return false;
 if(SendInput(UINT(events.size()),events.data(),sizeof(INPUT))!=events.size())return false;
 recent.remember((uintptr_t)target,out,GetTickCount64());
 if(diff&&out.size()<=1024){
   Sleep(40);
   ComPtr<IUIAutomationTextRangeArray> rr;
   ComPtr<IUIAutomationTextRange> current;
   int count=0,moved=0,d=1;
   std::wstring verify;
   if(same(target)&&SUCCEEDED(pattern->GetSelection(&rr))&&rr&&SUCCEEDED(rr->get_Length(&count))&&count==1&&
      SUCCEEDED(rr->GetElement(0,&current))&&current&&
      SUCCEEDED(current->CompareEndpoints(TextPatternRangeEndpoint_Start,current.Get(),TextPatternRangeEndpoint_End,&d))&&!d&&
      SUCCEEDED(current->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-int(out.size()),&moved))&&
      readRange(current.Get(),verify)&&verify==out&&same(target))current->Select();
 }
 HKL layouts[64];
 int count=GetKeyboardLayoutList(64,layouts);
 for(int i=0;i<count;i++)if(PRIMARYLANGID(LOWORD((ULONG_PTR)layouts[i]))==(flip::targetRussian(out)?LANG_RUSSIAN:LANG_ENGLISH)){
   PostMessageW(target,WM_INPUTLANGCHANGEREQUEST,0,(LPARAM)layouts[i]);break;
 }
 return true;
}
static DWORD WINAPI worker(LPVOID arg){
 HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 bool ok=false;
 if(SUCCEEDED(hr)){ok=change((HWND)arg);CoUninitialize();}
 PostMessageW(window,done,ok,0);
 return 0;
}
static LRESULT CALLBACK hook(int n,WPARAM msg,LPARAM data){
 if(n==HC_ACTION&&!paused){
   auto &e=*(KBDLLHOOKSTRUCT*)data;
   if(!(e.flags&LLKHF_INJECTED)){
    bool shift=e.vkCode==VK_LSHIFT||e.vkCode==VK_RSHIFT||e.vkCode==VK_SHIFT;
    if(!shift||((GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_CONTROL)|GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000))taps.cancel();
    else if(taps.shift(!(e.flags&LLKHF_UP),GetTickCount64()))PostMessageW(window,toggle,0,(LPARAM)GetForegroundWindow());
   }
 }
 return CallNextHookEx(keyboard,n,msg,data);
}
static void notifyIcon(DWORD op){
 DWORD light=1,sz=sizeof(light);
 RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&sz);
 dark=!light;
 tray.cbSize=sizeof(tray);tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;tray.uCallbackMessage=iconMsg;
 tray.hIcon=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(light?3:2),IMAGE_ICON,px(16),px(16),LR_SHARED);
 lstrcpyW(tray.szTip,paused?L"KeyFlip · Пауза":L"KeyFlip · Shift × 2");
 Shell_NotifyIconW(op,&tray);
}
static void paint(HWND w){
 PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps),m=CreateCompatibleDC(dc);
 RECT r;GetClientRect(w,&r);auto bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);auto old=SelectObject(m,bmp);
 auto rect=[&](int x,int y,int a,int b,int radius,COLORREF c){
   auto br=CreateSolidBrush(c);auto ob=SelectObject(m,br);auto op=SelectObject(m,GetStockObject(NULL_PEN));
   RoundRect(m,px(x),px(y),px(x+a),px(y+b),px(radius*2),px(radius*2));
   SelectObject(m,op);SelectObject(m,ob);DeleteObject(br);
 };
 auto text=[&](const wchar_t* s,int x,int y,int width,int size,int weight,COLORREF color,bool center=false){
   auto font=CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
   auto prev=SelectObject(m,font);SetBkMode(m,TRANSPARENT);SetTextColor(m,color);
   RECT b{px(x),px(y),px(x+width),px(y+size+10)};
   DrawTextW(m,s,-1,&b,DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|(center?DT_CENTER:DT_LEFT));SelectObject(m,prev);DeleteObject(font);
 };
 auto ink=dark?RGB(235,232,232):RGB(43,40,41),sub=dark?RGB(186,180,183):RGB(104,98,100);
 auto surface=dark?RGB(43,41,42):RGB(253,251,250),soft=dark?RGB(60,57,58):RGB(239,233,232);
 rect(0,0,460,340,0,dark?RGB(30,28,29):RGB(244,239,238));
 DrawIconEx(m,px(24),px(21),LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1)),px(44),px(44),0,nullptr,DI_NORMAL);
 text(L"KeyFlip",79,16,200,23,600,ink);
 text(paused?L"На паузе":L"Работает",80,43,160,13,500,paused?sub:dark?RGB(76,194,122):RGB(31,127,71));
 rect(314,26,110,34,11,hover?(dark?RGB(82,77,80):RGB(226,219,218)):surface);
 text(paused?L"Продолжить":L"На паузу",314,31,110,14,600,ink,true);
 rect(22,86,404,138,20,surface);
 text(L"Дважды нажмите Shift",32,101,384,18,600,ink,true);
 int step=int((GetTickCount64()-animation)/145);
 for(int i=0;i<2;++i){
   int x=133+96*i,y=149+(step==i?4:0);
   rect(x,y,86,48,11,soft);rect(x,y,86,44,11,step==i?RGB(10,102,216):dark?RGB(72,69,70):RGB(230,223,222));
   text(L"⇧  Shift",x,y+8,86,16,600,step==i?RGB(255,255,255):ink,true);
 }
 text(L"Выделите фразу, чтобы сменить её раскладку.",15,240,418,15,500,ink,true);
 text(L"Без выделения изменится последнее слово.",15,266,418,14,400,sub,true);
 text(L"ghbdtn   →   привет",15,301,418,15,600,dark?RGB(122,175,255):RGB(10,102,216),true);
 BitBlt(dc,0,0,r.right,r.bottom,m,0,0,SRCCOPY);SelectObject(m,old);DeleteObject(bmp);DeleteDC(m);EndPaint(w,&ps);
}
static void animate(HWND w){
 BOOL enabled=FALSE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);
 animation=enabled?GetTickCount64():0;
 if(enabled)SetTimer(w,1,145,nullptr);
 InvalidateRect(w,nullptr,FALSE);
}
static void show(HWND w){ShowWindow(w,SW_SHOWNORMAL);SetForegroundWindow(w);animate(w);}
static void pauseApp(HWND w){paused=!paused;taps.cancel();notifyIcon(NIM_MODIFY);InvalidateRect(w,nullptr,FALSE);}
static bool over(LPARAM pos){return LOWORD(pos)>=px(314)&&LOWORD(pos)<px(424)&&HIWORD(pos)>=px(26)&&HIWORD(pos)<px(60);}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==restartMsg&&msg){notifyIcon(NIM_ADD);return 0;}
 switch(msg){
 case WM_SETTINGCHANGE:notifyIcon(NIM_MODIFY);InvalidateRect(w,nullptr,FALSE);return 0;
 case WM_PAINT:paint(w);return 0;
 case WM_TIMER:if(wp==2){KillTimer(w,2);notifyIcon(NIM_MODIFY);return 0;}if(GetTickCount64()-animation>=290)KillTimer(w,1);InvalidateRect(w,nullptr,FALSE);return 0;
 case WM_MOUSEMOVE:if(hover!=over(lp)){hover=!hover;InvalidateRect(w,nullptr,FALSE);}return 0;
 case WM_LBUTTONUP:if(over(lp))pauseApp(w);return 0;
 case WM_KEYDOWN:if(wp==VK_ESCAPE)ShowWindow(w,SW_HIDE);if(wp==VK_SPACE)pauseApp(w);return 0;
 case WM_CLOSE:ShowWindow(w,SW_HIDE);return 0;
 case WM_QUERYENDSESSION:return TRUE;
 case WM_DESTROY:Shell_NotifyIconW(NIM_DELETE,&tray);UnhookWindowsHookEx(keyboard);PostQuitMessage(0);return 0;
 case WM_APP+8:show(w);return 0;
 case iconMsg:
  if(lp==WM_LBUTTONUP)show(w);
  if(lp==WM_RBUTTONUP){
   POINT p;GetCursorPos(&p);HMENU menu=CreatePopupMenu();
   AppendMenuW(menu,0,1,L"Открыть KeyFlip");AppendMenuW(menu,0,2,paused?L"Продолжить":L"На паузу");AppendMenuW(menu,0,3,L"Выйти");
   SetForegroundWindow(w);int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,w,nullptr);DestroyMenu(menu);
   if(cmd==1)show(w);if(cmd==2)pauseApp(w);if(cmd==3)DestroyWindow(w);
  }return 0;
 case toggle:
  if(!paused&&lp&&!busy.exchange(true)){
   HANDLE th=CreateThread(nullptr,0,worker,(LPVOID)lp,0,nullptr);
   if(th)CloseHandle(th);else busy=false;
  }return 0;
 case done:
   busy=false;
   if(wp){
    tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));Shell_NotifyIconW(NIM_MODIFY,&tray);
    SetTimer(w,2,450,nullptr);if(IsWindowVisible(w))animate(w);
   }
   return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR args,int){
 if(lstrcmpW(args,L"--self-test")==0)return recent.plan(1,L"zqwf сдщгв",10).output==L"яйца cloud"&&flip::convert(L"лштщ")==L"kino"?0:1;
 const wchar_t* name=L"KeyFlipWindowV1";
 auto mutex=CreateMutexW(nullptr,FALSE,L"Local\\KeyFlip.App");
 if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){auto old=FindWindowW(name,nullptr);if(old)PostMessageW(old,WM_APP+8,0,0);return 0;}
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
 dpi=GetDpiForSystem();restartMsg=RegisterWindowMessageW(L"TaskbarCreated");
 WNDCLASSW cls{};cls.hInstance=inst;cls.lpfnWndProc=proc;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=name;cls.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
 RegisterClassW(&cls);
 DWORD style=WS_CAPTION|WS_SYSMENU;
 RECT box{0,0,px(448),px(338)};AdjustWindowRectExForDpi(&box,style,FALSE,0,dpi);
 int width=box.right-box.left,height=box.bottom-box.top;
 window=CreateWindowExW(0,name,L"KeyFlip",style,(GetSystemMetrics(SM_CXSCREEN)-width)/2,(GetSystemMetrics(SM_CYSCREEN)-height)/2,width,height,nullptr,nullptr,inst,nullptr);
 if(!window)return 1;
 keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,hook,inst,0);
 if(!keyboard){MessageBoxW(window,L"Не удалось подключить клавиатуру.",L"KeyFlip",MB_ICONERROR);return 2;}
 notifyIcon(NIM_ADD);if(!wcsstr(args,L"--background"))show(window);
 MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
 return 0;
}
