#define KEYFLIP_TEST
#include <cstdio>
#include "../windows/main.cpp"

static constexpr wchar_t titlePrefix[]=L"KeyFlip-CI-caret-";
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
int main(){
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 1;
    ComPtr<IUIAutomation> ui;
    if(FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui))))return 2;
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
    if(!change(target,generation.load())){
        puts("A single gesture did not complete conversion");return 4;
    }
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
                puts("One gesture converted the unselected word; the caret and suffix were preserved.");
                return 0;
            }
        }
        Sleep(25);
    }
    puts("Browser content or caret did not match after one gesture.");
    return 6;
}
