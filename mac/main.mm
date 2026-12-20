#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ServiceManagement/ServiceManagement.h>
#include "../smart.h"
#include <vector>
#include "batch-paste.h"

static flip::Gesture taps;
static flip::Recent recent;
static id lastEditor;
static CFIndex lastEnd=-1;
static uint64_t editGeneration=0;
static NSString *priorID;
static NSString *lastRU;
static id typingEditor;
static pid_t typingEditorPID;

static id attr(AXUIElementRef element, CFStringRef name){
    CFTypeRef value=nullptr;
    if(AXUIElementCopyAttributeValue(element,name,&value)!=kAXErrorSuccess)return nil;
    return CFBridgingRelease(value);
}
static bool selection(AXUIElementRef element, CFRange &range){
    id val=attr(element,kAXSelectedTextRangeAttribute);
    return val && CFGetTypeID((__bridge CFTypeRef)val)==AXValueGetTypeID() &&
        AXValueGetValue((__bridge AXValueRef)val,kAXValueTypeCFRange,&range) &&
        range.location>=0 && range.length>=0;
}
static id axRange(CFRange range){
    return CFBridgingRelease(AXValueCreate(kAXValueTypeCFRange,&range));
}
// AX ranges count UTF-16 code units, even though wchar_t is 32-bit on macOS.
static constexpr NSUInteger bridgeChunk=128;
static std::wstring units(NSString *s){
    const NSUInteger length=s.length;
    std::wstring out(length,0);
    unichar buf[bridgeChunk];
    for(NSUInteger at=0;at<length;){
        const auto count=std::min(bridgeChunk,length-at);
        [s getCharacters:buf range:NSMakeRange(at,count)];
        std::copy_n(buf,count,out.begin()+at);
        at+=count;
    }
    return out;
}
static NSString *stringOf(const std::wstring &s){
    if(s.size()>bridgeChunk){
        const std::vector<unichar> u(s.begin(),s.end());
        return [NSString stringWithCharacters:u.data() length:u.size()];
    }
    unichar buf[bridgeChunk];
    std::copy(s.begin(),s.end(),buf);
    return [NSString stringWithCharacters:buf length:s.size()];
}
static NSString *sourceID(TISInputSourceRef s){
    return (__bridge NSString *)TISGetInputSourceProperty(s,kTISPropertyInputSourceID);
}
static void switchLayout(bool russian, bool undo){
    TISInputSourceRef active=TISCopyCurrentKeyboardInputSource();
    if(!active)return;
    NSString *before=sourceID(active);
    CFRelease(active);
    NSString *restore=priorID;
    priorID=before;
    if([before containsString:@"Russian"])lastRU=before;
    NSArray *sources=CFBridgingRelease(TISCreateInputSourceList(nullptr,false));
    NSArray *ids=russian?@[lastRU?:@"com.apple.keylayout.Russian",@"com.apple.keylayout.RussianWin",@"com.apple.keylayout.Russian"]:@[@"com.apple.keylayout.ABC",@"com.apple.keylayout.US"];
    if(undo&&restore)ids=[@[restore] arrayByAddingObjectsFromArray:ids];
    for(NSString *name in ids)for(id obj in sources){
        TISInputSourceRef s=(__bridge TISInputSourceRef)obj;
        if([sourceID(s) isEqualToString:name]&&TISSelectInputSource(s)==noErr)return;
    }
}
// Diagnostic state contains only permission flags and operation results.
static void diagnostic(NSString *stage){
    NSUserDefaults *defaults=NSUserDefaults.standardUserDefaults;
    [defaults setObject:@{@"stage":stage,@"accessibility":@(AXIsProcessTrusted()),@"input":@(CGPreflightListenEventAccess()),@"secure":@(IsSecureEventInputEnabled())} forKey:@"keyflipDiagnostic"];

}
static pid_t front(){return NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;}
// Some editors expose their focused control on the system object or the
// window, but not on the application object. Never edit an unfocused control.
static id focusedElement(AXUIElementRef app,pid_t pid){
    auto owned=[pid](id obj)->bool{
        if(!obj||CFGetTypeID((__bridge CFTypeRef)obj)!=AXUIElementGetTypeID())return false;
        pid_t owner=0;
        return AXUIElementGetPid((__bridge AXUIElementRef)obj,&owner)==kAXErrorSuccess&&owner==pid;
    };
    id obj=attr(app,kAXFocusedUIElementAttribute);
    if(owned(obj))return obj;
    __attribute__((objc_precise_lifetime)) id system=CFBridgingRelease(AXUIElementCreateSystemWide());
    auto sys=(__bridge AXUIElementRef)system;
    AXUIElementSetMessagingTimeout(sys,0.12);
    obj=attr(sys,kAXFocusedUIElementAttribute);
    if(owned(obj))return obj;
    id window=attr(app,kAXFocusedWindowAttribute);
    if(!owned(window))return nil;
    obj=attr((__bridge AXUIElementRef)window,kAXFocusedUIElementAttribute);
    return owned(obj)?obj:nil;
}
static bool activeRussian(){
    TISInputSourceRef active=TISCopyCurrentKeyboardInputSource();
    if(!active)return false;
    bool russian=[sourceID(active) containsString:@"Russian"];
    CFRelease(active);
    return russian;
}
// A double Shift is an explicit request. Only expand to a smart phrase
// when it changes the word at the caret. Otherwise flip this word alone.
static flip::Edit manualPlan(const flip::Recent &state,pid_t pid,
                             const std::wstring &text,bool selected,bool russian){
    auto edit=state.plan(pid,text,selected);
    if(edit.undo||(selected&&edit.output!=text))return edit;
    size_t end=text.size();
    while(end&&flip::space(text[end-1]))--end;
    size_t begin=selected?0:end;
    if(!selected)
        while(begin&&!flip::space(text[begin-1])&&text[begin-1]!=L'\n'&&text[begin-1]!=L'\r')--begin;
    if(begin==end)return {};
    if(!selected){
        const auto token=std::wstring_view(text).substr(begin,end-begin);
        const size_t span=text.size()-begin;
        if(edit.length>=span&&std::wstring_view(edit.output).substr(edit.length-span,token.size())!=token)
            return edit;
        // Don't interpret an address, path or handle as a single word.
        if(token.find_first_of(L"/\\@_#=")!=token.npos||flip::dottedName(token))return {};
        if(span>flip::smartSpan)return {};
    }
    auto part=text.substr(begin);
    auto output=part;
    size_t count=part.size();
    if(!selected){
        count=end-begin;
        while(count>1&&std::wstring_view(L",.:;!?…").find(part[count-1])!=std::wstring_view::npos)
            --count;
    }
    flip::convertInPlace(output.data(),count);
    if(output==part&&!russian){
        constexpr std::wstring_view eng=L"[];',.`{}:\"<>~";
        constexpr std::wstring_view rus=L"хъжэбюёХЪЖЭБЮЁ";
        for(auto &c:output){
            auto pos=eng.find(c);
            if(pos!=eng.npos)c=rus[pos];
        }
    }
    return output==part?flip::Edit{}:flip::Edit{part.size(),output};
}
static NSString *readRange(AXUIElementRef el,CFRange range){
    CFTypeRef value=nullptr;
    auto err=AXUIElementCopyParameterizedAttributeValue(el,kAXStringForRangeParameterizedAttribute,
        (__bridge CFTypeRef)axRange(range),&value);
    id str=err==kAXErrorSuccess?CFBridgingRelease(value):nil;
    if([str isKindOfClass:NSString.class]&&[str length]==(NSUInteger)range.length)return str;
    id text=attr(el,kAXValueAttribute);
    if(![text isKindOfClass:NSString.class]||range.location+range.length>(CFIndex)[text length])return nil;
    return [text substringWithRange:NSMakeRange(range.location,range.length)];
}
static bool protectedField(id role,id subrole){
    return !role||[role isEqual:NSAccessibilityUnknownRole]||
           [subrole isEqual:NSAccessibilitySecureTextFieldSubrole];
}
static bool currentTarget(id original,id focused,uint64_t generation){
    return generation==editGeneration&&[original isEqual:focused];
}
static bool safeEdit(id app,id obj,pid_t pid,uint64_t generation){
    if(generation!=editGeneration||front()!=pid||IsSecureEventInputEnabled())return false;
    auto el=(__bridge AXUIElementRef)obj;
    id focused=focusedElement((__bridge AXUIElementRef)app,pid);
    return !protectedField(attr(el,kAXRoleAttribute),attr(el,kAXSubroleAttribute))&&
           currentTarget(obj,focused,generation)&&
           front()==pid&&!IsSecureEventInputEnabled();
}
// Some editors collapse a replaced selection to its start. Correct that
// only while the same edit is current, never after other input or focus.
static void finishCaret(id app,id obj,pid_t pid,CFRange range,CFIndex end,
                        uint64_t generation,NSString *expected,bool retry){
    if(!safeEdit(app,obj,pid,generation))return;
    auto el=(__bridge AXUIElementRef)obj;
    CFRange pos;
    if(!selection(el,pos))return;
    const bool insertedSelection=pos.length&&(pos.length==range.length||pos.length==end-range.location);
    if(pos.location!=range.location||(pos.length&&!insertedSelection))return;
    if(![readRange(el,CFRangeMake(range.location,end-range.location)) isEqual:expected])return;
    CFRange check;
    if(!safeEdit(app,obj,pid,generation)||!selection(el,check)||
       check.location!=pos.location||check.length!=pos.length)return;
    AXUIElementSetAttributeValue(el,kAXSelectedTextRangeAttribute,
        (__bridge CFTypeRef)axRange(CFRangeMake(end,0)));
    if(retry)dispatch_after(dispatch_time(DISPATCH_TIME_NOW,25*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        finishCaret(app,obj,pid,range,end,generation,expected,false);
    });
}
// Adobe text engines can reflow after each synthetic input event. Wherever
// AX exposes the real text selection, prefer one native range edit and, if
// ignored, one paste instead of replaying Unicode keyboard events.
static bool adobeTextEngine(pid_t pid) {
    NSString *bundle = [NSRunningApplication runningApplicationWithProcessIdentifier:pid].bundleIdentifier.lowercaseString;
    for (NSString *name in @[@"com.adobe.photoshop", @"com.adobe.illustrator", @"com.adobe.indesign",
                             @"com.adobe.aftereffects", @"com.adobe.premierepro"]) {
        if ([bundle isEqual:name] || [bundle hasPrefix:[name stringByAppendingString:@"."]]) return true;
    }
    return false;
}
// Only collapse a temporary selection that we created from a caret.
// A failed operation must never clear the user's own selection.
static uint64_t temporarySelectionGeneration=0;
static void abandonSelection(id app,id obj,pid_t pid,CFRange range,const std::wstring &old,
                             uint64_t generation,NSString *reason){
    if(temporarySelectionGeneration==generation&&generation==editGeneration)
        finishCaret(app,obj,pid,range,range.location+range.length,generation,stringOf(old),false);
    diagnostic(reason);
}
static bool selectForEdit(id app,id obj,pid_t pid,CFRange range,const std::wstring &old,
                          uint64_t generation){
    if(!safeEdit(app,obj,pid,generation))return false;
    temporarySelectionGeneration=generation;
    if(AXUIElementSetAttributeValue((__bridge AXUIElementRef)obj,kAXSelectedTextRangeAttribute,
        (__bridge CFTypeRef)axRange(range))==kAXErrorSuccess)return true;
    abandonSelection(app,obj,pid,range,old,generation,@"selection-rejected");
    return false;
}
static bool batchPastePending;
static void checkBatchPaste(id app,id obj,pid_t pid,CFRange range,flip::Edit edit,std::wstring old,
                            uint64_t generation,NSPasteboard *board,NSInteger owner,
                            NSArray<NSPasteboardItem *> *previous,unsigned retries) {
    const bool current=safeEdit(app,obj,pid,generation);
    NSString *expected=stringOf(edit.output);
    CFRange inserted=CFRangeMake(range.location,expected.length);
    const bool confirmed=current&&[readRange((__bridge AXUIElementRef)obj,inserted) isEqual:expected];
    if(current&&!confirmed&&retries&&board.changeCount==owner){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            checkBatchPaste(app,obj,pid,range,edit,old,generation,board,owner,previous,retries-1);
        });
        return;
    }
    restoreBatchPaste(board,owner,previous);
    batchPastePending=false;
    if(!confirmed||!safeEdit(app,obj,pid,generation)){
        abandonSelection(app,obj,pid,range,old,generation,@"batch-paste-not-confirmed");
        return;
    }
    lastEnd=range.location+expected.length;
    finishCaret(app,obj,pid,range,lastEnd,generation,expected,false);
    lastEditor=obj;
    recent.remember(pid,old,edit.output);
    switchLayout(edit.russian(),edit.undo);
    diagnostic(@"converted-by-one-paste");
}
static bool pasteBatch(id app,id obj,pid_t pid,CFRange range,flip::Edit edit,
                       std::wstring old,uint64_t generation) {
    if(batchPastePending)return false;
    NSPasteboard *board=NSPasteboard.generalPasteboard;
    const NSInteger oldOwner=board.changeCount;
    auto previous=snapshotForBatchPaste(board);
    if(!previous||board.changeCount!=oldOwner)return false;

    // Create both events before touching the pasteboard. Target the PID,
    // recheck the selected range, and never retry by typing after posting.
    CGEventRef down=CGEventCreateKeyboardEvent(nullptr,kVK_ANSI_V,true);
    CGEventRef up=CGEventCreateKeyboardEvent(nullptr,kVK_ANSI_V,false);
    auto el=(__bridge AXUIElementRef)obj;
    CFRange selected;
    const bool ready=down&&up&&safeEdit(app,obj,pid,generation)&&
        selection(el,selected)&&selected.location==range.location&&selected.length==range.length&&
        [readRange(el,range) isEqual:stringOf(old)]&&safeEdit(app,obj,pid,generation)&&
        board.changeCount==oldOwner;
    bool posted=false;
    if(ready){
        NSInteger owner=[board prepareForNewContentsWithOptions:NSPasteboardContentsCurrentHostOnly];
        bool wrote=[board setString:stringOf(edit.output) forType:NSPasteboardTypeString];
        // The user may copy or change focus while the board is being written.
        if(wrote&&board.changeCount==owner&&safeEdit(app,obj,pid,generation)&&
           selection(el,selected)&&selected.location==range.location&&selected.length==range.length&&
           [readRange(el,range) isEqual:stringOf(old)]&&safeEdit(app,obj,pid,generation)&&
           board.changeCount==owner){
            for(CGEventRef event:{down,up}){
                CGEventSetFlags(event,kCGEventFlagMaskCommand);
                CGEventSetIntegerValueField(event,kCGEventSourceUserData,675432);
                CGEventPostToPid(pid,event);
            }
            batchPastePending=posted=true;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
                checkBatchPaste(app,obj,pid,range,edit,old,generation,board,owner,previous,29);
            });
        }else restoreBatchPaste(board,owner,previous);
    }
    if(down)CFRelease(down);
    if(up)CFRelease(up);
    return posted;
}
static void verifyEdit(id app,id obj,pid_t pid,CFRange range,flip::Edit edit,std::wstring old,
                       uint64_t generation,bool typed,unsigned retries){
    if(!safeEdit(app,obj,pid,generation))return;
    AXUIElementRef el=(__bridge AXUIElementRef)obj;
    NSString *expected=stringOf(edit.output);
    if([readRange(el,CFRangeMake(range.location,expected.length)) isEqual:expected]){
        lastEnd=range.location+expected.length;
        finishCaret(app,obj,pid,range,lastEnd,generation,expected,true);
        lastEditor=obj;
        recent.remember(pid,old,edit.output);
        switchLayout(edit.russian(),edit.undo);
        if(typed){typingEditor=obj; typingEditorPID=pid;}
        diagnostic(@"converted-verified");
        return;
    }
    if(retries){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,25*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            verifyEdit(app,obj,pid,range,edit,old,generation,typed,retries-1);
        });
        return;
    }
    if(typed){abandonSelection(app,obj,pid,range,old,generation,@"typing-not-confirmed");return;}
    CFRange check;
    if(!selection(el,check)||check.location!=range.location||check.length!=range.length||
       ![readRange(el,range) isEqual:stringOf(old)]||!safeEdit(app,obj,pid,generation)||
       !CGPreflightPostEventAccess()){
        abandonSelection(app,obj,pid,range,old,generation,@"replacement-not-confirmed");return;
    }

    if(adobeTextEngine(pid)){
        if(!pasteBatch(app,obj,pid,range,edit,old,generation))
            abandonSelection(app,obj,pid,range,old,generation,@"batch-paste-skipped");
        return;
    }

    for(NSUInteger at=0;at<expected.length;){
        UniChar chars[20];
        NSUInteger count=MIN(20,expected.length-at);
        if(count>1&&CFStringIsSurrogateHighCharacter([expected characterAtIndex:at+count-1]))--count;
        [expected getCharacters:chars range:NSMakeRange(at,count)];
        if(front()!=pid||IsSecureEventInputEnabled()||generation!=editGeneration)return;
        for(bool down:{true,false}){
            CGEventRef event=CGEventCreateKeyboardEvent(nullptr,0,down);
            if(!event){
                abandonSelection(app,obj,pid,range,old,generation,@"event-unavailable");
                return;
            }
            CGEventSetFlags(event,0);
            CGEventKeyboardSetUnicodeString(event,count,chars);
            CGEventSetIntegerValueField(event,kCGEventSourceUserData,675432);
            CGEventPostToPid(pid,event);
            CFRelease(event);
        }
        at+=count;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,25*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        verifyEdit(app,obj,pid,range,edit,old,generation,true,5);
    });
}
static bool matchesSelection(CFRange current,CFRange planned,id text,NSString *expected){
    return current.location==planned.location&&current.length==planned.length&&
        [text isKindOfClass:NSString.class]&&[text isEqualToString:expected];
}
static void finishEdit(id app,id obj,pid_t pid,CFRange range,flip::Edit edit,
                       std::wstring old,uint64_t generation,unsigned retries){
    if(!safeEdit(app,obj,pid,generation))return;
    AXUIElementRef el=(__bridge AXUIElementRef)obj;

    // Check capability before the final snapshot. An editor can change its
    // value while an accessibility round trip is in progress.
    Boolean writable=false;
    const auto capability=AXUIElementIsAttributeSettable(el,kAXSelectedTextAttribute,&writable);
    CFRange check;
    NSString *expected=stringOf(old);
    bool confirmed=false;
    const bool hasRange=selection(el,check);
    if(hasRange&&check.location==range.location&&check.length==range.length){
        id selected=attr(el,kAXSelectedTextAttribute);
        confirmed=matchesSelection(check,range,selected?:readRange(el,range),expected);
    }
    if(!confirmed){
        // Some clients collapse to the first character instead of selecting.
        // Don't leave a misplaced caret there while waiting for retries.
        const bool atStart=hasRange&&check.location==range.location&&!check.length;
        if(retries&&!atStart){
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,30*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
                finishEdit(app,obj,pid,range,edit,old,generation,retries-1);
            });
        }else abandonSelection(app,obj,pid,range,old,generation,@"selection-not-confirmed");
        return;
    }
    if(!safeEdit(app,obj,pid,generation))return;
    // If this editor already accepted the verified Unicode path, don't wait
    // on an accessibility replacement that it previously ignored.
    if((typingEditorPID==pid&&[typingEditor isEqual:obj])||
       capability==kAXErrorAttributeUnsupported||(capability==kAXErrorSuccess&&!writable)){
        verifyEdit(app,obj,pid,range,edit,old,generation,false,0);
        return;
    }
    NSString *out=stringOf(edit.output);
    const auto result=AXUIElementSetAttributeValue(el,kAXSelectedTextAttribute,(__bridge CFTypeRef)out);
    const bool rejected=result==kAXErrorAttributeUnsupported||result==kAXErrorNotImplemented;
    verifyEdit(app,obj,pid,range,edit,old,generation,false,rejected?0:3);
}
// A plain replacement cannot reconstruct multiple styles, links or attachments.
static bool uniformText(NSAttributedString *rich){
    if(!rich.length)return false;
    NSRange run;
    NSDictionary *style=[rich attributesAtIndex:0 effectiveRange:&run];
    return run.length==rich.length&&!style[NSAttachmentAttributeName]&&!style[NSLinkAttributeName]&&
        !style[(__bridge NSString *)kAXLinkTextAttribute]&&!style[(__bridge NSString *)kAXAttachmentTextAttribute];
}

static bool rangeSupportsPlainEdit(AXUIElementRef el,CFRange range,NSString *expected){
    CFTypeRef value=nullptr;
    auto err=AXUIElementCopyParameterizedAttributeValue(el,kAXAttributedStringForRangeParameterizedAttribute,
        (__bridge CFTypeRef)axRange(range),&value);
    // Plain controls need not implement attributed text. An inconclusive
    // response from a supported rich-text provider is not safe to overwrite.
    if(err==kAXErrorAttributeUnsupported||err==kAXErrorParameterizedAttributeUnsupported||
       err==kAXErrorNotImplemented)return true;
    if(err!=kAXErrorSuccess)return false;
    id rich=CFBridgingRelease(value);
    return [rich isKindOfClass:NSAttributedString.class]&&[[rich string] isEqual:expected]&&uniformText(rich);
}
// Whole-value writes are only safe in a plain, short input, with no
// attachment or multiline content. Never do this in a rich edit document.
static bool replacePlainValue(id app,id obj,pid_t pid,CFRange initial,CFRange range,
                              const flip::Edit &edit,const std::wstring &old,uint64_t generation){
    if(initial.length||initial.location!=range.location+range.length)return false;
    AXUIElementRef el=(__bridge AXUIElementRef)obj;
    id role=attr(el,kAXRoleAttribute);
    if(![role isEqual:@"AXTextField"]&&![role isEqual:@"AXTextArea"])return false;
    Boolean writable=false;
    if(AXUIElementIsAttributeSettable(el,kAXValueAttribute,&writable)!=kAXErrorSuccess||!writable)return false;
    id value=attr(el,kAXValueAttribute);
    if(![value isKindOfClass:NSString.class])return false;
    NSString *before=value;
    if(before.length>256||before.length!=(NSUInteger)initial.location||
       [before rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location!=NSNotFound||
       [before rangeOfString:@"\uFFFC"].location!=NSNotFound||
       ![[before substringFromIndex:range.location] isEqualToString:stringOf(old)])return false;
    if([role isEqual:@"AXTextArea"]){
        // A multiline control may be a rich composer. Require an accessibility
        // text snapshot covering its entire value with no differing formatting.
        CFTypeRef attrValue=nullptr;
        if(AXUIElementCopyParameterizedAttributeValue(el,kAXAttributedStringForRangeParameterizedAttribute,
             (__bridge CFTypeRef)axRange(CFRangeMake(0,before.length)),&attrValue)!=kAXErrorSuccess)return false;
        id rich=CFBridgingRelease(attrValue);
        if(![rich isKindOfClass:NSAttributedString.class]||![[rich string] isEqual:before])return false;
        if(!uniformText(rich))return false;
    }
    CFRange check;
    if(!safeEdit(app,obj,pid,generation)||!selection(el,check)||check.location!=initial.location||check.length||
       ![attr(el,kAXValueAttribute) isEqual:before])return false;
    NSString *out=[[before substringToIndex:range.location] stringByAppendingString:stringOf(edit.output)];
    id caret=axRange(CFRangeMake(out.length,0));
    if(!safeEdit(app,obj,pid,generation))return false;
    auto status=AXUIElementSetAttributeValue(el,kAXValueAttribute,(__bridge CFTypeRef)out);
    if(status==kAXErrorAttributeUnsupported||status==kAXErrorNotImplemented||status==kAXErrorIllegalArgument)return false;
    // Keep the text write and caret restore adjacent. Reading back the field
    // first adds a round trip during which the editor can paint the start.
    if(status==kAXErrorSuccess&&safeEdit(app,obj,pid,generation))
        AXUIElementSetAttributeValue(el,kAXSelectedTextRangeAttribute,(__bridge CFTypeRef)caret);
    if(!safeEdit(app,obj,pid,generation))return true;
    if([attr(el,kAXValueAttribute) isEqual:out]){
        CFRange after;
        if(!selection(el,after)||after.location!=(CFIndex)out.length||after.length)
            AXUIElementSetAttributeValue(el,kAXSelectedTextRangeAttribute,(__bridge CFTypeRef)caret);
        verifyEdit(app,obj,pid,range,edit,old,generation,true,0);
        diagnostic(@"converted-without-selection");
        return true;
    }
    // A client may acknowledge a write before applying it. Don't send another
    // edit while it could still be pending; verify on a later main-queue turn.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,25*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if(!safeEdit(app,obj,pid,generation))return;
        // Use one value snapshot for both branches. A second read can see a
        // different editor state and disagree with the first comparison.
        id current=attr(el,kAXValueAttribute);
        CFRange delayedCheck;
        if([current isEqual:out]){
            if(!safeEdit(app,obj,pid,generation))return;
            AXUIElementSetAttributeValue(el,kAXSelectedTextRangeAttribute,(__bridge CFTypeRef)caret);
            verifyEdit(app,obj,pid,range,edit,old,generation,true,0);
            diagnostic(@"converted-without-selection");
        }else if([current isEqual:before]&&selection(el,delayedCheck)&&
                  delayedCheck.location==initial.location&&!delayedCheck.length&&
                  safeEdit(app,obj,pid,generation)){
            if(!selectForEdit(app,obj,pid,range,old,generation))return;
            finishEdit(app,obj,pid,range,edit,old,generation,5);
        }
    });
    return true;
}
static bool change(){
    if(batchPastePending)return false;
    if(!AXIsProcessTrusted()){diagnostic(@"needs-accessibility");return false;}
    if(IsSecureEventInputEnabled()){diagnostic(@"secure-input");return false;}
    pid_t pid=front();
    if(pid<=0||pid==getpid())return false;
     __attribute__((objc_precise_lifetime)) id app=CFBridgingRelease(AXUIElementCreateApplication(pid));
    AXUIElementRef a=(__bridge AXUIElementRef)app;
    AXUIElementSetMessagingTimeout(a,0.12);
     __attribute__((objc_precise_lifetime)) id obj=focusedElement(a,pid);
    if(!obj){diagnostic(@"no-focused-element");return false;}
    AXUIElementRef el=(__bridge AXUIElementRef)obj;
    AXUIElementSetMessagingTimeout(el,0.12);
    if(protectedField(attr(el,kAXRoleAttribute),attr(el,kAXSubroleAttribute)))return false;
    CFRange initial;
    if(!selection(el,initial)||initial.length>(CFIndex)flip::limit){diagnostic(@"no-selection-range");return false;}
    bool selected=initial.length>0;
    if(recent.length&&(![lastEditor isEqual:obj]||initial.location+initial.length!=lastEnd))recent={};
    CFRange scope=initial;
    if(!selected){
        scope.length=std::min<CFIndex>(scope.location,std::max<size_t>(129,recent.length));
        if(!scope.length){diagnostic(@"empty-prefix");return false;}
        scope.location-=scope.length;
    }
    id raw=nil;
    if(selected)raw=attr(el,kAXSelectedTextAttribute);
    if(!raw){
        CFTypeRef value=nullptr;
        if(AXUIElementCopyParameterizedAttributeValue(el,kAXStringForRangeParameterizedAttribute,(__bridge CFTypeRef)axRange(scope),&value)==kAXErrorSuccess)
            raw=CFBridgingRelease(value);
        else {
            id text=attr(el,kAXValueAttribute);
            if(![text isKindOfClass:NSString.class]||scope.location+scope.length>(CFIndex)[text length]){diagnostic(@"no-text-range");return false;}
            raw=[text substringWithRange:NSMakeRange(scope.location,scope.length)];
        }
    }
    if(![raw isKindOfClass:NSString.class]||[raw length]!=(NSUInteger)scope.length)return false;
    auto input=units(raw);
    auto edit=manualPlan(recent,pid,input,selected,activeRussian());
    if(!edit.length||(!selected&&!edit.undo&&edit.length>128)){diagnostic(@"no-edit");return false;}
    auto old=input.substr(input.size()-edit.length);
    if(old==edit.output)return false;
    CFRange range=CFRangeMake(scope.location+scope.length-edit.length,edit.length),check;

    if(front()!=pid||IsSecureEventInputEnabled()||![obj isEqual:focusedElement(a,pid)]||
       !selection(el,check)||check.location!=initial.location||check.length!=initial.length)return false;
    if(!rangeSupportsPlainEdit(el,range,stringOf(old))){
        diagnostic(@"unsupported-formatting");
        return false;
    }
    const auto generation=++editGeneration;
    if(!selected&&!adobeTextEngine(pid)&&replacePlainValue(app,obj,pid,initial,range,edit,old,generation))return true;

    if(!selected){
        // The whole-value attempt may have queried the editor several times.
        // Don't highlight a suffix from the original snapshot if it moved.
        if(!selection(el,check)||check.location!=initial.location||check.length!=initial.length||
           ![readRange(el,range) isEqualToString:stringOf(old)]||!safeEdit(app,obj,pid,generation))return false;
        if(!selectForEdit(app,obj,pid,range,old,generation))return false;
    }
    finishEdit(app,obj,pid,range,edit,old,generation,5);
    return true;
}

@interface KeyFlip:NSObject<NSApplicationDelegate>
@property(strong) NSStatusItem *item;
@property(strong) NSArray<NSImage*> *icons;
@property(strong) id monitor;

@property BOOL paused;
@property(strong) NSPanel *panel;
@property(strong) NSMutableArray<NSButton *> *checks;
@property(strong) NSMutableArray<NSButton *> *actions;
@property(strong) NSTextField *hint;
@property(strong) NSTimer *permissionPanelTimer;
@end

@implementation KeyFlip
-(void)drawIcon {
    BOOL enabled=self.monitor && !self.paused;
    self.item.button.image=self.icons[enabled?0:1];
    self.item.button.toolTip=!self.monitor?@"keyflip · проверить доступ":enabled?@"keyflip · включено":@"keyflip · выключено";
    [self.item.button setAccessibilityLabel:self.item.button.toolTip];
}

-(void)requestPermission:(NSButton *)sender {
    BOOL input=sender.tag==1;
    self.checks[sender.tag].state=NSControlStateValueOff;
    if(input ? CGPreflightListenEventAccess() : AXIsProcessTrusted())return;
    if(input) CGRequestListenEventAccess();
    else AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString*)kAXTrustedCheckOptionPrompt:@YES});
    NSString *pane=input?@"Privacy_ListenEvent":@"Privacy_Accessibility";
    NSString *url=[@"x-apple.systempreferences:com.apple.preference.security?" stringByAppendingString:pane];
    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:url]];
}

-(void)makePanel {
    self.panel=[[NSPanel alloc] initWithContentRect:NSMakeRect(0,0,380,224)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable
        backing:NSBackingStoreBuffered defer:NO];
    self.panel.title=@"keyflip";
    self.panel.releasedWhenClosed=NO;
    self.panel.hidesOnDeactivate=NO;
    NSView *body=self.panel.contentView;
    NSTextField *title=[NSTextField labelWithString:@"доступ для двойного shift"];
    title.font=[NSFont systemFontOfSize:17 weight:NSFontWeightSemibold];
    title.frame=NSMakeRect(20,181,340,24);
    [body addSubview:title];
    self.checks=[NSMutableArray array];
    self.actions=[NSMutableArray array];
    NSArray *names=@[@"универсальный доступ",@"мониторинг ввода"];
    NSArray *details=@[@"чтобы заменить текст в поле ввода",@"чтобы распознать два нажатия shift"];
    for(NSInteger i=0;i<2;++i){
        CGFloat y=144-56*i;
        NSButton *check=[NSButton checkboxWithTitle:names[i] target:self action:@selector(requestPermission:)];
        check.frame=NSMakeRect(20,y,240,22);
        check.tag=i;
        [body addSubview:check];
        [self.checks addObject:check];
        NSTextField *detail=[NSTextField labelWithString:details[i]];
        detail.font=[NSFont systemFontOfSize:12];
        detail.textColor=NSColor.secondaryLabelColor;
        detail.frame=NSMakeRect(40,y-19,289,18);
        [body addSubview:detail];
        NSButton *button=[NSButton buttonWithTitle:@"открыть" target:self action:@selector(requestPermission:)];
        button.tag=i;
        button.frame=NSMakeRect(268,y-6,96,32);
        [button setAccessibilityLabel:[@"открыть " stringByAppendingString:names[i]]];
        [body addSubview:button];
        [self.actions addObject:button];
    }
    self.hint=[NSTextField wrappingLabelWithString:@""];
    self.hint.frame=NSMakeRect(20,10,340,42);
    self.hint.font=[NSFont systemFontOfSize:12];
    self.hint.textColor=NSColor.secondaryLabelColor;
    [body addSubview:self.hint];
    [self.panel center];
}

-(void)refresh {
    bool granted[]={AXIsProcessTrusted()!=0, CGPreflightListenEventAccess()!=0};
    BOOL ready=granted[0] && granted[1];
    if(ready && !self.monitor) [self attach];
    if(!ready && self.monitor){
        [NSEvent removeMonitor:self.monitor];
        self.monitor=nil;
        taps.cancel();
        recent={};
    }
    NSString *status=ready?(self.monitor?@"ready":@"monitor-failed"):(granted[0]?@"needs-input":granted[1]?@"needs-accessibility":@"needs-both");
    static NSString *previous=nil;
    if(![status isEqual:previous]){
        diagnostic(status);
        previous=status;
        [self drawIcon];
    }
    if(!self.panel)return;
    for(NSInteger i=0;i<2;++i){
        self.checks[i].state=granted[i]?NSControlStateValueOn:NSControlStateValueOff;
        self.checks[i].enabled=!granted[i];
        self.actions[i].hidden=granted[i];
    }
    self.hint.stringValue=!ready?@"нажмите «открыть» и разрешите keyflip в настройках macos. галочки обновятся сами.":
        !self.monitor?@"доступ выдан. перезапустите keyflip.":
        self.paused?@"доступ выдан. нажмите «k» в строке меню для включения.":@"всё готово. попробуйте набрать ghbdtn и дважды нажать shift.";
}

-(void)showPermissions:(id)sender {
    if(!self.panel)[self makePanel];
    [self refresh];
    [NSApp activateIgnoringOtherApps:YES];
    [self.panel makeKeyAndOrderFront:nil];
    if(!self.permissionPanelTimer){
        __weak KeyFlip *weakSelf=self;
        self.permissionPanelTimer=[NSTimer scheduledTimerWithTimeInterval:1 repeats:YES block:^(NSTimer *timer){
            KeyFlip *owner=weakSelf;
            if(!owner||!owner.panel.isVisible){
                [timer invalidate];
                owner.permissionPanelTimer=nil;
                return;
            }
            [owner refresh];
        }];
        self.permissionPanelTimer.tolerance=0.15;
    }
}

-(BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible {
    [self showPermissions:nil];
    return YES;
}

-(void)attach {
    self.monitor=[NSEvent addGlobalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged|NSEventMaskKeyDown|NSEventMaskLeftMouseDown|NSEventMaskRightMouseDown handler:^(NSEvent *e){
        if(self.paused)return;
        const auto type=e.type;
        if(type!=NSEventTypeFlagsChanged){
            if(type==NSEventTypeKeyDown){
                CGEventRef event=e.CGEvent;
                if(event&&CGEventGetIntegerValueField(event,kCGEventSourceUserData)==675432)return;
            }
            ++editGeneration;taps.cancel();
            if(recent.length)recent={};
            return;
        }
        if((e.keyCode!=56&&e.keyCode!=60)||(e.modifierFlags&(NSEventModifierFlagOption|NSEventModifierFlagCommand|NSEventModifierFlagControl))){
            taps.cancel();return;
        }
        if(taps.shift((e.modifierFlags&NSEventModifierFlagShift)!=0,uint64_t(e.timestamp*1000))){change();}

    }];
    diagnostic(self.monitor?@"monitor-started":@"monitor-failed");
}
-(void)checkUpdates {
    NSString *bundle=NSBundle.mainBundle.bundlePath;
    NSString *script=[NSBundle.mainBundle pathForResource:@"check-updates" ofType:@"sh"];
    if(!script||!([bundle isEqualToString:@"/Applications/keyflip.app"]||
                  [bundle isEqualToString:@"/Applications/KeyFlip.app"]))return;
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:@"/bin/bash"];
    task.arguments=@[script,bundle,[NSString stringWithFormat:@"%d",getpid()]];
    task.standardInput=NSFileHandle.fileHandleWithNullDevice;
    task.standardOutput=NSFileHandle.fileHandleWithNullDevice;
    task.standardError=NSFileHandle.fileHandleWithNullDevice;
    [task launchAndReturnError:nil];
}
-(void)checkUpdateSchedule {
    [self checkUpdates];
    NSTimer *timer=[NSTimer scheduledTimerWithTimeInterval:86400 repeats:YES block:^(NSTimer *t){
        [self checkUpdates];
    }];
    timer.tolerance=900;
}
-(NSString *)loginAgentPath {
    return [@"~/Library/LaunchAgents/local.keyflip.login.plist" stringByExpandingTildeInPath];
}
-(void)configureLoginAgent:(BOOL)enable {
    NSString *bundle=NSBundle.mainBundle.bundlePath;
    if(![[bundle stringByDeletingLastPathComponent] isEqualToString:@"/Applications"])return;
    NSString *path=[self loginAgentPath];
    NSFileManager *fm=NSFileManager.defaultManager;
    NSString *domain=[NSString stringWithFormat:@"gui/%u",getuid()];
    if(enable){
        if([fm fileExistsAtPath:path])return;
        if(![fm createDirectoryAtPath:[path stringByDeletingLastPathComponent]
            withIntermediateDirectories:YES attributes:nil error:nil])return;
        NSDictionary *plist=@{@"Label":@"local.keyflip.login",@"RunAtLoad":@YES,
            @"ProgramArguments":@[@"/usr/bin/open",@"-gj",bundle]};
        NSData *bytes=[NSPropertyListSerialization dataWithPropertyList:plist
            format:NSPropertyListXMLFormat_v1_0 options:0 error:nil];
        if(![bytes writeToFile:path options:NSDataWritingAtomic error:nil])return;
    }else{
        if(![fm removeItemAtPath:path error:nil])return;
    }
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:@"/bin/launchctl"];
    task.arguments=enable?@[@"bootstrap",domain,path]:
        @[@"bootout",[domain stringByAppendingString:@"/local.keyflip.login"]];
    task.standardInput=NSFileHandle.fileHandleWithNullDevice;
    task.standardOutput=NSFileHandle.fileHandleWithNullDevice;
    task.standardError=NSFileHandle.fileHandleWithNullDevice;
    [task launchAndReturnError:nil];
}
-(void)enableLogin {
    SMAppService *service=SMAppService.mainAppService;
    if(service.status==SMAppServiceStatusEnabled||service.status==SMAppServiceStatusRequiresApproval)return;
    const auto status=service.status;
    NSError *error=nil;
    if(![service registerAndReturnError:&error]&&
       status==SMAppServiceStatusNotFound&&service.status==SMAppServiceStatusNotFound)
        [self configureLoginAgent:YES];
}
-(void)toggleLogin:(id)sender {
    SMAppService *service=SMAppService.mainAppService;
    if([NSFileManager.defaultManager fileExistsAtPath:[self loginAgentPath]]){
        [self configureLoginAgent:NO];
        return;
    }
    switch(service.status){
        case SMAppServiceStatusEnabled: [service unregisterAndReturnError:nil]; break;
        case SMAppServiceStatusRequiresApproval: [SMAppService openSystemSettingsLoginItems]; break;
        default: [self enableLogin]; break;
    }
}
-(void)clicked:(id)sender {
    if(NSApp.currentEvent.type==NSEventTypeRightMouseUp||(NSApp.currentEvent.modifierFlags&NSEventModifierFlagControl)){
        NSMenu *menu=[NSMenu new];
        NSMenuItem *permissions=[menu addItemWithTitle:@"проверить доступ" action:@selector(showPermissions:) keyEquivalent:@""];
        permissions.target=self;
        NSMenuItem *login=[menu addItemWithTitle:@"открывать при входе" action:@selector(toggleLogin:) keyEquivalent:@""];
        login.target=self;
        login.state=(SMAppService.mainAppService.status==SMAppServiceStatusEnabled||
                     [NSFileManager.defaultManager fileExistsAtPath:[self loginAgentPath]])?NSControlStateValueOn:NSControlStateValueOff;
        [menu addItemWithTitle:@"завершить keyflip" action:@selector(terminate:) keyEquivalent:@""];
        [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0,-3) inView:self.item.button];return;
    }
    [self refresh];
    if(!self.monitor){
        [self showPermissions:nil];
        return;
    }
    taps.cancel();
    recent={};
    ++editGeneration;
    self.paused=!self.paused;
    [self drawIcon];
}
-(void)applicationDidFinishLaunching:(NSNotification*)note {
    self.item=[NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    NSMutableArray *icons=[NSMutableArray array];
    for(NSString *state in @[@"on",@"off"]){
        NSString *file=[NSBundle.mainBundle pathForResource:[NSString stringWithFormat:@"tray-%@",state] ofType:@"png"];
        NSImage *img=[[NSImage alloc] initWithContentsOfFile:file];
        img.size=NSMakeSize(17,17);[img setTemplate:YES];[icons addObject:img];
    }
    self.icons=icons;[self drawIcon];
    self.item.button.target=self;self.item.button.action=@selector(clicked:);
    [self.item.button sendActionOn:NSEventMaskLeftMouseUp|NSEventMaskRightMouseUp];
    NSUserDefaults *settings=NSUserDefaults.standardUserDefaults;
    if(![settings boolForKey:@"loginConfigured"]&&
       [[NSBundle.mainBundle.bundlePath stringByDeletingLastPathComponent] isEqualToString:@"/Applications"]){
        if(![NSFileManager.defaultManager fileExistsAtPath:[self loginAgentPath]])[self enableLogin];
        if(SMAppService.mainAppService.status==SMAppServiceStatusEnabled||
           SMAppService.mainAppService.status==SMAppServiceStatusRequiresApproval||
           [NSFileManager.defaultManager fileExistsAtPath:[self loginAgentPath]])
            [settings setBool:YES forKey:@"loginConfigured"];
    }
    NSTimer *startupUpdate=[NSTimer scheduledTimerWithTimeInterval:60 repeats:NO block:^(NSTimer *t){
        [self checkUpdateSchedule];
    }];
    startupUpdate.tolerance=15;
    [self refresh];
}
@end
int main(int argc,char**argv){
 @autoreleasepool {
    if(argc>1&&!strcmp(argv[1],"--login-status")){
        printf("%ld\n",(long)SMAppService.mainAppService.status);
        return 0;
    }
    if(argc>1&&!strcmp(argv[1],"--self-test")){
        // A surrogate pair straddles the chunk boundary; embedded NUL is data.
        std::wstring bridge(bridgeChunk-1,L'x');
        bridge += {0xd83d,0xde42,0,L'я'};
        NSString *bridged=stringOf(bridge);
        if(bridged.length!=bridge.size()||units(bridged)!=bridge||
           [bridged characterAtIndex:bridgeChunk+1]!=0)return 8;
        if(![stringOf(L"") isEqualToString:@""]||
           ![stringOf(std::wstring(bridgeChunk,L'x')) isEqualToString:
             [@"" stringByPaddingToLength:bridgeChunk withString:@"x" startingAtIndex:0]])return 9;
        auto target=CFRangeMake(17,3); // Emoji uses two UTF-16 units.
        if(!matchesSelection(target,target,@"q🙂",@"q🙂")||
           matchesSelection(CFRangeMake(18,3),target,@"q🙂",@"q🙂")||
           matchesSelection(CFRangeMake(17,2),target,@"q🙂",@"q🙂")||
           matchesSelection(target,target,nil,@"q🙂")||
           matchesSelection(target,target,@"x🙂",@"q🙂"))return 10;
        flip::Recent r;
        for(auto token:{L"support@example.com",L"https://site/ghbdtn",L"title.psd"}){
            if(manualPlan(r,1,token,false,false).length)return 11;
        }
        for(NSString *sample in @[@"Z",@"z",@"Я",@"я",@"привет",@"hello",@"SDK"]){
            auto input=units(sample);
            if(manualPlan(r,1,input,false,false).output!=flip::convert(input))return 12;
        }
        auto forced=manualPlan(r,1,units(@"keep xyz123"),false,false);
        if(![stringOf(forced.output) isEqual:@"чня123"]||forced.length!=6)return 3;
        auto mixed=manualPlan(r,1,units(@"keep qя🙂"),false,false);
        if(![stringOf(mixed.output) isEqual:@"йz🙂"])return 4;
        auto punctuation=manualPlan(r,1,units(@"keep [;]"),false,false);
        if(![stringOf(punctuation.output) isEqual:@"хжъ"])return 5;
        auto numbers=manualPlan(r,1,units(@"keep 123🙂"),false,false);
        if(numbers.length)return 6;
        auto selected=manualPlan(r,1,units(@"привет foo123"),true,false);
        if(![stringOf(selected.output) isEqual:@"ghbdtn ащщ123"])return 7;
        auto e=r.plan(1,units(@"напиши zqwf сдщгв"));
        if(![stringOf(e.output) isEqual:@"яйца cloud"])return 1;
        r.remember(1,units(@"zqwf сдщгв"),e.output);
        return [stringOf(r.plan(1,e.output).output) isEqual:@"zqwf сдщгв"]?0:2;
    }
    NSApplication *app=NSApplication.sharedApplication;
    __attribute__((objc_precise_lifetime)) KeyFlip *delegate=[KeyFlip new];app.delegate=delegate;[app run];
 }
 return 0;
}
