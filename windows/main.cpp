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
#include "update.h"
#include "batch-clipboard.h"
using Microsoft::WRL::ComPtr;
static HWND window;
static NOTIFYICONDATAW tray{};
static HHOOK keyboard;
static flip::Gesture taps;
static flip::Recent recent;
static HKL previousLayout;
static std::atomic<unsigned> generation{0};
static unsigned previousGeneration=0;
static bool paused;

static std::atomic<bool> busy{false};
// Only written after claiming busy; the worker reads this accepted request.
static std::atomic<unsigned> workerGeneration{0};
static UINT restartMsg;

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
static bool rejected(int line){
#ifdef KEYFLIP_TEST
  printf("rejected at line %d\n",line);
#endif
  return false;
}
static bool finishEdit(HWND target,HKL currentLayout,const std::wstring& s,const std::wstring& out,unsigned snapshot,bool undo,bool russian){
 recent.remember((uintptr_t)target,s,out);
 previousGeneration=snapshot;
 auto restore=previousLayout;
 previousLayout=currentLayout;
 if(undo&&restore){
   PostMessageW(target,WM_INPUTLANGCHANGEREQUEST,0,(LPARAM)restore);
   return true;
 }
 HKL layouts[64];
 int count=GetKeyboardLayoutList(64,layouts);
 for(int i=0;i<count;i++)if(PRIMARYLANGID(LOWORD((ULONG_PTR)layouts[i]))==(russian?LANG_RUSSIAN:LANG_ENGLISH)){
   PostMessageW(target,WM_INPUTLANGCHANGEREQUEST,0,(LPARAM)layouts[i]);break;
 }
 return true;
}

// Classic EDIT does not always publish UIA TextPattern. Address only the
// focused control and use its native selection and undo-aware replace.
static HWND focusedWindow(HWND target){
 GUITHREADINFO info{}; info.cbSize=sizeof(info);
 return GetGUIThreadInfo(GetWindowThreadProcessId(target,nullptr),&info)?info.hwndFocus:nullptr;
}
static bool classic(HWND target, HWND field, HKL layout, unsigned snapshot){
 if(generation!=snapshot||!same(target)||!IsWindowEnabled(field)||(GetWindowLongPtrW(field,GWL_STYLE)&(ES_PASSWORD|ES_READONLY)))return false;
 auto msg=[&](UINT id,WPARAM wp=0,LPARAM lp=0)->LRESULT{
   DWORD_PTR result=0;
   if(!SendMessageTimeoutW(field,id,wp,lp,SMTO_ABORTIFHUNG|SMTO_BLOCK,180,&result))return -1;
   return (LRESULT)result;
 };
 if(msg(EM_GETPASSWORDCHAR)!=0)return false;
 DWORD start=0,end=0;
 msg(EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
 if(!end||end<start||end-start>flip::limit)return false;
 DWORD from=start==end?end-std::min<DWORD>(end,(DWORD)std::max<size_t>(129,recent.length)):start;
 // Limit the buffer even in very long documents.
 if(end>65535)return false;
 std::vector<wchar_t> text(end+1);
 if(msg(WM_GETTEXT,end+1,(LPARAM)text.data())!=end)return false;
 std::wstring s(text.data()+from,end-from);
 const bool russian=PRIMARYLANGID(LOWORD((ULONG_PTR)layout))==LANG_RUSSIAN;
 auto edit=flip::manualPlan(recent,(uintptr_t)field,s,start!=end,russian);
 if(!edit.length||edit.length>s.size()||(!edit.undo&&start==end&&edit.length>128))return false;
 s.erase(0,s.size()-edit.length);
 if(edit.output==s)return false;
 DWORD a=0,b=0;
 msg(EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
 if(a!=start||b!=end||!same(target)||generation!=snapshot||focusedWindow(target)!=field)return false;
 // The range can stay put while the editor replaces its contents.
 const auto stillCurrent=[&](DWORD left,std::wstring_view expected){
   if(generation!=snapshot||!same(target)||focusedWindow(target)!=field)return false;
   if(!IsWindowEnabled(field)||(GetWindowLongPtrW(field,GWL_STYLE)&(ES_PASSWORD|ES_READONLY))||
      msg(EM_GETPASSWORDCHAR)!=0)return false;
   if(msg(WM_GETTEXT,end+1,(LPARAM)text.data())!=end||
      std::wstring_view(text.data()+end-expected.size(),expected.size())!=expected)return false;
   if(msg(EM_GETSEL,(WPARAM)&a,(LPARAM)&b)==-1)return false;
   return a==left&&b==end&&generation==snapshot&&same(target)&&focusedWindow(target)==field;
 };
 if(start==end)msg(EM_SETSEL,end-edit.length,end);
 if(!stillCurrent(end-edit.length,s))return false;
 if(msg(EM_REPLACESEL,TRUE,(LPARAM)edit.output.c_str())==-1)return false;
 // EM_REPLACESEL has no success result. Never arm undo on a rejected write.
 if(!stillCurrent(end,edit.output))return false;
 bool ok=finishEdit(target,layout,s,edit.output,snapshot,edit.undo,edit.russian());
 recent.owner=(uintptr_t)field;
 return ok;
}
// Some RichEdit providers keep reporting IsPassword=false after
// EM_SETPASSWORDCHAR. Consult the focused native control as well.
static bool richEditWritable(HWND field){
    DWORD_PTR mask=0;
    return IsWindowEnabled(field)&&
           !(GetWindowLongPtrW(field,GWL_STYLE)&(ES_PASSWORD|ES_READONLY))&&
           SendMessageTimeoutW(field,EM_GETPASSWORDCHAR,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,180,&mask)&&!mask;
}
enum class SelectionState { invalid, refreshing, originalCaret, requestedRange };
// A provider may acknowledge Select before its editor commits the new range.
// Wait only while the original caret is still verified, never select twice.
template<class Read,class Delay> static SelectionState settleSelection(Read read,Delay delay){
 for(int i=0;;++i){
   const auto state=read();
   if((state!=SelectionState::originalCaret&&state!=SelectionState::refreshing)||i==8)return state;
   delay();
 }
}
static bool change(HWND target,unsigned snapshot){
 // A newer key event may have arrived while this gesture was queued.
 if(generation!=snapshot||!same(target))return false;
 if(previousGeneration!=snapshot)recent={};
 HKL currentLayout=GetKeyboardLayout(GetWindowThreadProcessId(target,nullptr));
 HWND focus=focusedWindow(target); wchar_t name[32]{};
 if(focus&&GetClassNameW(focus,name,32)&&!lstrcmpiW(name,L"Edit"))return classic(target,focus,currentLayout,snapshot);
 const bool richEdit=_wcsnicmp(name,L"RichEdit",8)==0;
 if(richEdit&&!richEditWritable(focus))return false;
 ComPtr<IUIAutomation> ui;
 if(FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui))))return rejected(__LINE__);
 ComPtr<IUIAutomationElement> field;
 BOOL secret=TRUE,focused=FALSE;
 if(FAILED(ui->GetFocusedElement(&field))||!field||FAILED(field->get_CurrentIsPassword(&secret))||secret)return rejected(__LINE__);
 ComPtr<IUIAutomationTextPattern> pattern;
 if(FAILED(field->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&pattern)))||!pattern)return rejected(__LINE__);
 ComPtr<IUIAutomationTextRangeArray> ranges;
 int n=0;
 if(FAILED(pattern->GetSelection(&ranges))||!ranges||FAILED(ranges->get_Length(&n))||n!=1)return rejected(__LINE__);
 ComPtr<IUIAutomationTextRange> range;
 if(FAILED(ranges->GetElement(0,&range))||!range)return rejected(__LINE__);
 int diff=0;
 if(FAILED(range->CompareEndpoints(TextPatternRangeEndpoint_Start,range.Get(),TextPatternRangeEndpoint_End,&diff)))return rejected(__LINE__);
 std::wstring s;
 flip::Edit edit;
 if(!diff){
    int moved=0;
    if(FAILED(range->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-int(std::max<size_t>(129,recent.length)),&moved))||!moved)return rejected(__LINE__);
    if(!readRange(range.Get(),s))return rejected(__LINE__);
    const bool russian=PRIMARYLANGID(LOWORD((ULONG_PTR)currentLayout))==LANG_RUSSIAN;
    edit=flip::manualPlan(recent,(uintptr_t)focus,s,false,russian);
    if(!edit.length||(!edit.undo&&edit.length>128))return rejected(__LINE__);
    auto first=s.size()-edit.length;
    auto length=int(edit.length);
    if(FAILED(range->MoveEndpointByRange(TextPatternRangeEndpoint_Start,range.Get(),TextPatternRangeEndpoint_End)))return rejected(__LINE__);
    if(FAILED(range->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-length,&moved))||moved!=-length)return rejected(__LINE__);
    std::wstring check;
    if(!readRange(range.Get(),check)||std::wstring_view(check)!=std::wstring_view(s).substr(first))return rejected(__LINE__);
    s.swap(check);
 }else if(!readRange(range.Get(),s))return rejected(__LINE__);
 if(diff)edit=flip::manualPlan(recent,(uintptr_t)focus,s,true,
                            PRIMARYLANGID(LOWORD((ULONG_PTR)currentLayout))==LANG_RUSSIAN);
 const auto &out=edit.output;
 if(out==s||generation!=snapshot||!same(target))return rejected(__LINE__);
 // UIA TextPattern has no write operation. Restrict clipboard paste to
 // verifiable text fields; Photoshop needs its own live compatibility test.
 DWORD pid=0;
 GetWindowThreadProcessId(target,&pid);
 HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(!process)return false;
 wchar_t executable[MAX_PATH]{};
 DWORD size=MAX_PATH;
 bool named=QueryFullProcessImageNameW(process,0,executable,&size)!=0;
 CloseHandle(process);
 const auto *base=wcsrchr(executable,L'\\');
 if(!named||!base||!lstrcmpiW(base+1,L"Photoshop.exe"))return false;
 const auto focusedAndWritable=[&]{
    BOOL enabled=FALSE;
    return generation==snapshot&&same(target)&&focusedWindow(target)==focus&&
        (!richEdit||richEditWritable(focus))&&SUCCEEDED(field->get_CurrentIsEnabled(&enabled))&&enabled&&
        SUCCEEDED(field->get_CurrentIsPassword(&secret))&&!secret&&
        SUCCEEDED(field->get_CurrentHasKeyboardFocus(&focused))&&focused;
 };
 auto selectionState=[&]{
    if(!focusedAndWritable())return SelectionState::invalid;
    ComPtr<IUIAutomationElement> currentField;
    BOOL sameField=FALSE;
    if(FAILED(ui->GetFocusedElement(&currentField))||!currentField||
       FAILED(ui->CompareElements(field.Get(),currentField.Get(),&sameField))||!sameField)
        return SelectionState::invalid;
    ComPtr<IUIAutomationTextRangeArray> selection;
    ComPtr<IUIAutomationTextRange> current;
    const auto readSelection=pattern->GetSelection(&selection);
    if(FAILED(readSelection)||!selection||FAILED(selection->get_Length(&n))||n==0)
       return SelectionState::refreshing;
    if(n!=1)return SelectionState::invalid;
    if(FAILED(selection->GetElement(0,&current))||!current)return SelectionState::refreshing;
    int endsAtEnd=0,startAtStart=0,startAtEnd=0;
    if(FAILED(current->CompareEndpoints(TextPatternRangeEndpoint_End,range.Get(),
           TextPatternRangeEndpoint_End,&endsAtEnd))||endsAtEnd||
       FAILED(current->CompareEndpoints(TextPatternRangeEndpoint_Start,range.Get(),
           TextPatternRangeEndpoint_Start,&startAtStart))||
       FAILED(current->CompareEndpoints(TextPatternRangeEndpoint_Start,range.Get(),
           TextPatternRangeEndpoint_End,&startAtEnd))||(startAtStart&&startAtEnd))
        return SelectionState::invalid;
    std::wstring contents;
    if(!readRange(range.Get(),contents)||contents!=s||!focusedAndWritable())return SelectionState::invalid;
    return startAtEnd?SelectionState::requestedRange:SelectionState::originalCaret;
 };
 if(out.empty())return rejected(__LINE__);
 const auto restoreCaret=[&]{
    if(diff||selectionState()!=SelectionState::requestedRange)return;
    ComPtr<IUIAutomationTextRange> caret;
    if(SUCCEEDED(range->Clone(&caret))&&caret&&
       SUCCEEDED(caret->MoveEndpointByRange(TextPatternRangeEndpoint_Start,range.Get(),TextPatternRangeEndpoint_End))&&
       selectionState()==SelectionState::requestedRange)caret->Select();
 };
 BatchClipboard clipboard(window);
 if(!clipboard.capture())return rejected(__LINE__);
 if(!diff){
    if(selectionState()!=SelectionState::originalCaret)return rejected(__LINE__);
    if(FAILED(range->Select())){restoreCaret();return rejected(__LINE__);}
    if(settleSelection(selectionState,[]{Sleep(12);})!=SelectionState::requestedRange){
        restoreCaret();return rejected(__LINE__);
    }
 }
 if(selectionState()!=SelectionState::requestedRange){restoreCaret();return rejected(__LINE__);}
 if(!clipboard.set(out,[&]{return generation==snapshot&&same(target)&&focusedWindow(target)==focus;})||
    selectionState()!=SelectionState::requestedRange||!sendOnePaste()){
    clipboard.restore();restoreCaret();return rejected(__LINE__);
 }
 // Only remember undo and change layouts after the editor confirms the
 // whole insertion and the collapsed caret. Never replay a failed paste.
 const auto pasteLanded=[&]{
    ComPtr<IUIAutomationTextRangeArray> selection;
    ComPtr<IUIAutomationTextRange> cursor;
    int count=0,delta=0,moved=0;
    std::wstring actual;
    return SUCCEEDED(pattern->GetSelection(&selection))&&selection&&
       SUCCEEDED(selection->get_Length(&count))&&count==1&&
       SUCCEEDED(selection->GetElement(0,&cursor))&&cursor&&
       SUCCEEDED(cursor->CompareEndpoints(TextPatternRangeEndpoint_Start,cursor.Get(),TextPatternRangeEndpoint_End,&delta))&&!delta&&
       SUCCEEDED(cursor->MoveEndpointByUnit(TextPatternRangeEndpoint_Start,TextUnit_Character,-int(out.size()),&moved))&&
       readRange(cursor.Get(),actual)&&actual==out;
 };
 bool landed=false;
 for(int i=0;i<24&&focusedAndWritable();++i){
    if(pasteLanded()){landed=true;break;}
    Sleep(8);
 }
 clipboard.restore();
 if(!landed||!focusedAndWritable()){restoreCaret();return rejected(__LINE__);}
 bool ok=finishEdit(target,currentLayout,s,out,snapshot,edit.undo,edit.russian());
 recent.owner=(uintptr_t)focus;
 return ok;
}
static DWORD WINAPI worker(LPVOID arg){
 HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 bool ok=false;
 if(SUCCEEDED(hr)){ok=change((HWND)arg,workerGeneration.load());CoUninitialize();}
 PostMessageW(window,done,ok,0);
 return 0;
}
static LRESULT CALLBACK hook(int n,WPARAM msg,LPARAM data){
 if(n==HC_ACTION&&!paused){
   auto &e=*(KBDLLHOOKSTRUCT*)data;
   if(!(e.flags&LLKHF_INJECTED)){
    bool shift=e.vkCode==VK_LSHIFT||e.vkCode==VK_RSHIFT||e.vkCode==VK_SHIFT;
    if(!shift)++generation;
    if(!shift||((GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_CONTROL)|GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000))taps.cancel();
    else if(taps.shift(!(e.flags&LLKHF_UP),GetTickCount64()))
      PostMessageW(window,toggle,(WPARAM)generation.load(),(LPARAM)GetForegroundWindow());
   }
 }
 return CallNextHookEx(keyboard,n,msg,data);
}
static void notifyIcon(DWORD op){
 DWORD light=0,sz=sizeof(light);
 RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&sz);

 tray.cbSize=sizeof(tray);tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;tray.uCallbackMessage=iconMsg;
 tray.hIcon=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW((light?4:2)+int(paused)),IMAGE_ICON,px(16),px(16),LR_SHARED);
 lstrcpyW(tray.szTip,paused?L"keyflip · выключено":L"keyflip · включено");
 Shell_NotifyIconW(op,&tray);
}
static void pauseApp(HWND){
 paused=!paused;taps.cancel();++generation;
 notifyIcon(NIM_MODIFY);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==restartMsg&&msg){notifyIcon(NIM_ADD);return 0;}
 switch(msg){
 case WM_THEMECHANGED:case WM_SETTINGCHANGE:notifyIcon(NIM_MODIFY);return 0;

 case WM_TIMER:
   if(wp==1){
      KillTimer(w,1);SetTimer(w,2,86400000,nullptr);
   }
   if(wp==1||wp==2){
      auto task=CreateThread(nullptr,0,kfupdate::check,w,0,nullptr);
      if(task)CloseHandle(task);
      return 0;
   }
   if(wp==3){KillTimer(w,3);PostMessageW(w,kfupdate::ready,kfupdate::pending.load(),0);return 0;}
   break;
 case kfupdate::ready:
   if(!wp||wp!=kfupdate::pending.load())return 0;
   if(!busy)DestroyWindow(w);else SetTimer(w,3,200,nullptr);
   return 0;
 case WM_QUERYENDSESSION:return TRUE;
 case WM_DESTROY:Shell_NotifyIconW(NIM_DELETE,&tray);UnhookWindowsHookEx(keyboard);PostQuitMessage(0);return 0;
 case WM_APP+8:if(paused)pauseApp(w);return 0;
 case iconMsg:
  if(lp==WM_LBUTTONUP)pauseApp(w);
  if(lp==WM_RBUTTONUP){
   POINT p;GetCursorPos(&p);HMENU menu=CreatePopupMenu();
   AppendMenuW(menu,0,2,paused?L"включить":L"выключить");AppendMenuW(menu,0,3,L"выйти");
   SetForegroundWindow(w);int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,w,nullptr);DestroyMenu(menu);
   if(cmd==2)pauseApp(w);if(cmd==3)DestroyWindow(w);
  }return 0;
 case toggle:
  if(!paused&&lp&&wp==generation.load()&&!busy.exchange(true)){
   workerGeneration.store((unsigned)wp);
   HANDLE th=CreateThread(nullptr,0,worker,(LPVOID)lp,0,nullptr);
   if(th)CloseHandle(th);else busy=false;
  }return 0;
 case done:busy=false;return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR args,int){
 if(wcsncmp(args,L"--apply-update ",15)==0){
   wchar_t *end=nullptr;
   auto id=wcstoul(args+15,&end,10);
   return id&&end&&!*end?kfupdate::apply(id):1;
 }
 if(wcsncmp(args,L"--verify-version=",17)==0)
    return lstrcmpW(args+17,kfupdate::version)==0?0:1;
 if(lstrcmpW(args,L"--self-test")==0)return recent.plan(1,L"zqwf сдщгв").output==L"яйца cloud"&&flip::convert(L"лштщ")==L"kino"&&kfupdate::selfTest()?0:1;
 const wchar_t* name=L"KeyFlipWindowV1";
 auto mutex=CreateMutexW(nullptr,FALSE,L"Local\\KeyFlip.App");
 if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){auto old=FindWindowW(name,nullptr);if(old)PostMessageW(old,WM_APP+8,0,0);return 0;}
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
 dpi=GetDpiForSystem();restartMsg=RegisterWindowMessageW(L"TaskbarCreated");
 WNDCLASSW cls{};cls.hInstance=inst;cls.lpfnWndProc=proc;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=name;cls.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
 RegisterClassW(&cls);
 window=CreateWindowExW(WS_EX_TOOLWINDOW,name,L"keyflip",WS_POPUP,0,0,0,0,nullptr,nullptr,inst,nullptr);
 if(!window)return 1;
 keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,hook,inst,0);
 if(!keyboard){MessageBoxW(window,L"не удалось подключить клавиатуру.",L"keyflip",MB_ICONERROR);return 2;}
 notifyIcon(NIM_ADD);
 kfupdate::removeOldHelpers();
 SetTimer(window,1,60000,nullptr);
 MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
 return 0;
}
