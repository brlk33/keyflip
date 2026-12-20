// Feed the production edit path a local NSTextView behind a simulated AX client.
// No global keyboard events, system pasteboard, layout changes or user fields.
#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ServiceManagement/ServiceManagement.h>
#include <cassert>
static NSTextView *view;
static AXUIElementRef field;
static bool collapse, mismatch, refused;
static unsigned writes;
static pid_t testPID=24680;
static AXError getAttr(AXUIElementRef el,CFStringRef name,CFTypeRef *value){
    if(CFEqual(name,kAXFocusedUIElementAttribute)){*value=CFRetain(field);return kAXErrorSuccess;}
    if(CFEqual(name,kAXRoleAttribute)){*value=CFRetain(kAXTextAreaRole);return kAXErrorSuccess;}
    if(CFEqual(name,kAXSelectedTextRangeAttribute)){
        NSRange pos=view.selectedRange;
        CFRange r=CFRangeMake(pos.location,pos.length);
        *value=AXValueCreate(kAXValueTypeCFRange,&r);
        return kAXErrorSuccess;
    }
    if(CFEqual(name,kAXValueAttribute)||CFEqual(name,kAXSelectedTextAttribute)){
        NSString *s=CFEqual(name,kAXValueAttribute)?view.string:
            (mismatch?@"":[view.string substringWithRange:view.selectedRange]);
        *value=CFBridgingRetain(s);
        return kAXErrorSuccess;
    }
    return kAXErrorAttributeUnsupported;
}
static AXError putAttr(AXUIElementRef el,CFStringRef name,CFTypeRef value){
    assert(CFEqual(el,field));
    if(CFEqual(name,kAXSelectedTextRangeAttribute)){
        CFRange r;
        assert(AXValueGetValue((AXValueRef)value,kAXValueTypeCFRange,&r));
        [view setAccessibilitySelectedTextRange:NSMakeRange(r.location,collapse?0:r.length)];
        return kAXErrorSuccess;
    }
    assert(CFEqual(name,kAXSelectedTextAttribute));
    ++writes;
    if(refused)return kAXErrorNotImplemented;
    [view setAccessibilitySelectedText:(__bridge NSString*)value];
    return kAXErrorSuccess;
}
@interface FakeWorkspace : NSObject
+(FakeWorkspace*)sharedWorkspace;
-(FakeWorkspace*)frontmostApplication;
-(pid_t)processIdentifier;
-(BOOL)openURL:(NSURL*)url;
@end
@implementation FakeWorkspace
+(FakeWorkspace*)sharedWorkspace{return [FakeWorkspace new];}
-(FakeWorkspace*)frontmostApplication{return self;}
-(pid_t)processIdentifier{return testPID;}
-(BOOL)openURL:(NSURL*)url{abort();}
@end
#define NSWorkspace FakeWorkspace
#define AXUIElementCopyAttributeValue getAttr
#define AXUIElementSetAttributeValue putAttr
#define AXUIElementCopyParameterizedAttributeValue(...) kAXErrorParameterizedAttributeUnsupported
#define AXUIElementIsAttributeSettable(e,n,w) (*(w)=CFEqual(n,kAXSelectedTextAttribute),kAXErrorSuccess)
#define AXIsProcessTrusted() true
#define IsSecureEventInputEnabled() false
#define CGPreflightPostEventAccess() false
#define CGEventPostToPid(...) abort()
#define TISSelectInputSource(...) noErr
#define main keyflipApplicationMain
#include "../mac/main.mm"
#undef main
static void reset(NSString *text){
    recent={};++editGeneration;
    collapse=mismatch=refused=false;
    writes=0;
    view.string=text;
    view.selectedRange=NSMakeRange(text.length,0);
}
static void drain(){[NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.32]];}
int main(){@autoreleasepool{
    [NSApplication sharedApplication];
    field=AXUIElementCreateApplication(testPID);
    NSWindow *window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,500,130)
        styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    view=[[NSTextView alloc] initWithFrame:window.contentView.bounds];
    [window.contentView addSubview:view];[window makeFirstResponder:view];
    for(int failure=0;failure<3;++failure){
        reset(@"хочется xnj,s ");
        collapse=failure==0;mismatch=failure==1;refused=failure==2;
        assert(change());
        if(collapse)assert(view.selectedRange.location==view.string.length);
        drain();
        assert([view.string isEqual:@"хочется xnj,s "]);
        if(!NSEqualRanges(view.selectedRange,NSMakeRange(view.string.length,0))){
            NSLog(@"failure %d left caret at %@",failure,NSStringFromRange(view.selectedRange));return 1;
        }
        assert(!recent.length);
    }
    reset(@"хочется xnj,s ");refused=true;
    view.selectedRange=NSMakeRange(8,5);assert(change());drain();
    assert(NSEqualRanges(view.selectedRange,NSMakeRange(8,5)));
    reset(@"хочется xnj,s ");mismatch=true;assert(change());
    ++editGeneration;view.selectedRange=NSMakeRange(8,0);drain();
    assert(NSEqualRanges(view.selectedRange,NSMakeRange(8,0)));
    reset(@"хочется xnj,s ");mismatch=true;assert(change());
    view.string=@"хочется другое";view.selectedRange=NSMakeRange(8,0);drain();
    assert(NSEqualRanges(view.selectedRange,NSMakeRange(8,0)));
    for(NSArray *pair in @[@[@"Z",@"Я"],@[@"я",@"z"],@[@"привет",@"ghbdtn"],@[@"хочется чтобы ",@"хочется xnj,s "],
         @[@"ghbdtn привет",@"ghbdtn ghbdtn"],@[@"🙂 hello!",@"🙂 руддщ!"],@[@"руддщ привет ghbdtn",@"hello привет привет"]]){
        reset(pair[0]);assert(change());
        assert(writes==1&&[view.string isEqual:pair[1]]);
        assert(NSEqualRanges(view.selectedRange,NSMakeRange(view.string.length,0)));
        assert(change()&&writes==2&&[view.string isEqual:pair[0]]);
        assert(NSEqualRanges(view.selectedRange,NSMakeRange(view.string.length,0)));
    }
    reset(@"хочется чтобы конец");
    view.selectedRange=NSMakeRange(13,0);
    assert(change()&&[view.string isEqual:@"хочется xnj,s конец"]);
    assert(NSEqualRanges(view.selectedRange,NSMakeRange(13,0)));
    assert(change()&&[view.string isEqual:@"хочется чтобы конец"]);
    reset(@"до Я привет после");
    view.selectedRange=NSMakeRange(3,8);
    assert(change()&&[view.string isEqual:@"до Z ghbdtn после"]);
    assert(change()&&[view.string isEqual:@"до Я привет после"]);
    reset(@"ghbdtn Z");
    assert(change()&&[view.string isEqual:@"ghbdtn Я"]);
    CFRelease(field);
    puts("caret and gesture tests passed");
}}
