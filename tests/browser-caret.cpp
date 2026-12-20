#define KEYFLIP_TEST
#include <cstdio>
#include "../windows/main.cpp"

static std::wstring titlePrefix;
static BOOL CALLBACK findBrowser(HWND w,LPARAM data){
    if(!IsWindowVisible(w))return TRUE;
    wchar_t title[256]{};
    GetWindowTextW(w,title,256);
    if(std::wstring_view(title).rfind(titlePrefix,0)!=0)return TRUE;
    *reinterpret_cast<HWND*>(data)=w;
    return FALSE;
}
static bool focusBrowser(HWND target){
    if(GetForegroundWindow()==target)return true;
    SetForegroundWindow(target);
    return GetForegroundWindow()==target;
}
int main(int argc,char **argv){
    if(argc!=2)return 14;
    if(!strcmp(argv[1],"search"))titlePrefix=L"KeyFlip-CI-caret-search";
    else if(!strcmp(argv[1],"chat"))titlePrefix=L"KeyFlip-CI-caret-chat";
    else return 14;
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
    ComPtr<IUIAutomation> ui;
    if(FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui))))return 2;
    window=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,nullptr,nullptr,nullptr,nullptr);
    if(!window||!OpenClipboard(window))return 7;
    const wchar_t original[]=L"KeyFlip CI clipboard before paste";
    auto sample=GlobalAlloc(GMEM_MOVEABLE,sizeof original);
    if(!sample){CloseClipboard();return 8;}
    auto data=GlobalLock(sample);
    if(!data){GlobalFree(sample);CloseClipboard();return 8;}
    std::memcpy(data,original,sizeof original);
    GlobalUnlock(sample);
    if(!EmptyClipboard()||!SetClipboardData(CF_UNICODETEXT,sample)){
        GlobalFree(sample);CloseClipboard();return 9;
    }
    // Reproduce clipboard state after a Windows screenshot, without using
    // any real screenshot or clipboard owned by a person.
    auto bitmap=CreateBitmap(2,2,1,32,nullptr);
    if(!bitmap||!SetClipboardData(CF_BITMAP,bitmap)){
        if(bitmap)DeleteObject(bitmap);
        CloseClipboard();return 15;
    }
    CloseClipboard();
    HWND target=nullptr;
    ComPtr<IUIAutomationElement> field;
    for(int i=0;i<60;++i){
        EnumWindows(findBrowser,reinterpret_cast<LPARAM>(&target));
        if(target&&focusBrowser(target)&&SUCCEEDED(ui->GetFocusedElement(&field))&&field){
            BSTR name=nullptr;
            const bool named=SUCCEEDED(field->get_CurrentName(&name))&&name&&
                             std::wstring_view(name)==L"KeyFlip CI input";
            SysFreeString(name);
            if(named)break;
            field.Reset();
        }
        Sleep(250);
    }
    if(!field){puts("Isolated browser fixture did not receive focus");return 3;}
    // Window activation can briefly precede the renderer publishing its
    // initial text and selection through UIA. Wait for a stable fixture.
    bool fixtureReady=false;
    for(int i=0,stable=0;i<60;++i){
        ComPtr<IUIAutomationTextPattern> setup;
        ComPtr<IUIAutomationTextRange> doc,caret;
        ComPtr<IUIAutomationTextRangeArray> selection;
        std::wstring value,prefix;
        int n=0,delta=0;
        bool ready=GetForegroundWindow()==target&&
          SUCCEEDED(field->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&setup)))&&setup&&
          SUCCEEDED(setup->get_DocumentRange(&doc))&&doc&&readRange(doc.Get(),value)&&value==L"prefix Z! tail"&&
          SUCCEEDED(setup->GetSelection(&selection))&&selection&&SUCCEEDED(selection->get_Length(&n))&&n==1&&
          SUCCEEDED(selection->GetElement(0,&caret))&&caret&&
          SUCCEEDED(caret->CompareEndpoints(TextPatternRangeEndpoint_Start,caret.Get(),TextPatternRangeEndpoint_End,&delta))&&!delta&&
          SUCCEEDED(doc->MoveEndpointByRange(TextPatternRangeEndpoint_End,caret.Get(),TextPatternRangeEndpoint_End))&&
          readRange(doc.Get(),prefix)&&prefix==L"prefix Z!";
        stable=ready?stable+1:0;
        if(stable==3){fixtureReady=true;break;}
        Sleep(25);
    }
    if(!fixtureReady){puts("Fixture text and caret did not initialize.");return 13;}
    if(!change(target,generation.load())){
        puts("A single gesture did not complete conversion");return 4;
    }
    if(!OpenClipboard(window))return 10;
    auto restored=GetClipboardData(CF_UNICODETEXT);
    auto restoredText=restored?static_cast<const wchar_t*>(GlobalLock(restored)):nullptr;
    const bool restoredOK=restoredText&&std::wstring_view(restoredText)==original;
    if(restoredText)GlobalUnlock(restored);
    BITMAP dims{};
    auto restoredBitmap=GetClipboardData(CF_BITMAP);
    const bool bitmapOK=restoredBitmap&&GetObjectW(restoredBitmap,sizeof dims,&dims)==sizeof dims&&dims.bmWidth==2&&dims.bmHeight==2;
    CloseClipboard();
    if(!restoredOK||!bitmapOK){puts("Previous clipboard text was not restored.");return 11;}
    ComPtr<IUIAutomationTextPattern> text;
    if(FAILED(field->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(&text)))||!text)return 5;
    for(int i=0;i<40;++i){
        ComPtr<IUIAutomationTextRange> doc;
        std::wstring value;
        if(SUCCEEDED(text->get_DocumentRange(&doc))&&doc&&readRange(doc.Get(),value)&&
           value==L"prefix Я! tail"){
            ComPtr<IUIAutomationTextRangeArray> selections;
            ComPtr<IUIAutomationTextRange> caret;
            int count=0,diff=1;
            std::wstring prefix;
            if(SUCCEEDED(text->GetSelection(&selections))&&selections&&
               SUCCEEDED(selections->get_Length(&count))&&count==1&&
               SUCCEEDED(selections->GetElement(0,&caret))&&caret&&
               SUCCEEDED(caret->CompareEndpoints(TextPatternRangeEndpoint_Start,caret.Get(),
                   TextPatternRangeEndpoint_End,&diff))&&!diff&&
               SUCCEEDED(doc->MoveEndpointByRange(TextPatternRangeEndpoint_End,caret.Get(),
                   TextPatternRangeEndpoint_End))&&readRange(doc.Get(),prefix)&&prefix==L"prefix Я!"){
                wchar_t title[256]{};
                GetWindowTextW(target,title,256);
                if(std::wstring_view(title).find(L"paste=1:typed=0")==std::wstring_view::npos){
                    Sleep(25);continue;
                }
                puts("One paste, zero typed characters; caret, suffix and clipboard preserved.");
                return 0;
            }
        }
        Sleep(25);
    }
    puts("Browser content or caret did not match after one gesture.");
    return 6;
}
