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
static DWORD WINAPI runEdit(LPVOID w){
 CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 bool ok=change((HWND)w);
 CoUninitialize();return ok;
}
int main(){
 HWND w=CreateWindowExW(0,L"STATIC",L"KeyFlip test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,20,20,500,130,nullptr,nullptr,nullptr,nullptr);
 HWND e=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,10,10,450,50,w,nullptr,nullptr,nullptr);
 SetForegroundWindow(w); SetFocus(e);pump(300);
 if(GetForegroundWindow()!=w||GetFocus()!=e){puts("No desktop focus");return 2;}
 auto check=[&](const wchar_t *expected){
   HANDLE t=CreateThread(nullptr,0,runEdit,w,0,nullptr);
   while(WaitForSingleObject(t,0)==WAIT_TIMEOUT)pump(20);
   DWORD ok=0;GetExitCodeThread(t,&ok);CloseHandle(t);pump(250);
   wchar_t text[200]{};GetWindowTextW(e,text,200);
   printf("change %lu length %zu expected %zu\n",ok,wcslen(text),wcslen(expected));return ok&&std::wstring(text)==expected;
 };
 SetWindowTextW(e,L"test zqwf сдщгв");SendMessageW(e,EM_SETSEL,15,15);pump(80);
 if(!check(L"test яйца cloud"))return 3;
 if(!check(L"test zqwf сдщгв"))return 4;
 SetWindowTextW(e,L"xx ghbdtn vbh zz");SendMessageW(e,EM_SETSEL,3,13);pump(80);
 if(!check(L"xx привет мир zz"))return 5;
 const std::wstring mixed=L"и потом j,yjdb yf нашем сайте и dtplt!";
 SetWindowTextW(e,mixed.c_str());SendMessageW(e,EM_SETSEL,mixed.size(),mixed.size());pump(80);
 if(!check(L"и потом обнови на нашем сайте и везде!"))return 6;
 DWORD start=0,end=0;SendMessageW(e,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
 if(start!=end||end!=mixed.size())return 7;
 if(!check(mixed.c_str()))return 8;
 DestroyWindow(w);return 0;
}
