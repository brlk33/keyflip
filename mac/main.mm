#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ServiceManagement/ServiceManagement.h>
#include "../smart.h"
#include <vector>

static flip::Gesture taps;
static flip::Recent recent;
static CFIndex lastEnd=-1;
static NSString *priorID;
static NSString *lastRU;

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
static std::wstring units(NSString *s){
    std::wstring out(s.length,0);
    for(NSUInteger i=0;i<s.length;++i)out[i]=[s characterAtIndex:i];
    return out;
}
static NSString *stringOf(const std::wstring &s){
    std::vector<unichar> u(s.begin(),s.end());
    return [NSString stringWithCharacters:u.data() length:u.size()];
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
static pid_t front(){return NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;}
static bool change(){
    if(IsSecureEventInputEnabled())return false;
    pid_t pid=front();
    if(pid<=0||pid==getpid())return false;
     __attribute__((objc_precise_lifetime)) id app=CFBridgingRelease(AXUIElementCreateApplication(pid));
    AXUIElementRef a=(__bridge AXUIElementRef)app;
    AXUIElementSetMessagingTimeout(a,0.12);
     __attribute__((objc_precise_lifetime)) id obj=attr(a,kAXFocusedUIElementAttribute);
    if(!obj)return false;
    AXUIElementRef el=(__bridge AXUIElementRef)obj;
    AXUIElementSetMessagingTimeout(el,0.12);
    if([attr(el,kAXSubroleAttribute) isEqual:@"AXSecureTextField"])return false;
    CFRange initial;
    if(!selection(el,initial)||initial.length>(CFIndex)flip::limit)return false;
    bool selected=initial.length>0;
    if(!selected&&initial.location!=lastEnd)recent={};
    CFRange scope=initial;
    if(!selected){
        scope.length=std::min<CFIndex>(scope.location,std::max<size_t>(129,recent.length));
        if(!scope.length)return false;
        scope.location-=scope.length;
    }
    id raw=nil;
    if(selected)raw=attr(el,kAXSelectedTextAttribute);
    if(!raw){
        CFTypeRef value=nullptr;
        if(AXUIElementCopyParameterizedAttributeValue(el,kAXStringForRangeParameterizedAttribute,(__bridge CFTypeRef)axRange(scope),&value)!=kAXErrorSuccess)return false;
        raw=CFBridgingRelease(value);
    }
    if(![raw isKindOfClass:NSString.class]||[raw length]!=(NSUInteger)scope.length)return false;
    auto input=units(raw);
    auto edit=recent.plan(pid,input,selected);
    if(!edit.length||(!selected&&!edit.undo&&edit.length>128))return false;
    auto old=input.substr(input.size()-edit.length);
    if(old==edit.output)return false;
    CFRange range=CFRangeMake(scope.location+scope.length-edit.length,edit.length),check;
    if(front()!=pid||IsSecureEventInputEnabled()||![obj isEqual:attr(a,kAXFocusedUIElementAttribute)]||
       !selection(el,check)||check.location!=initial.location||check.length!=initial.length)return false;
    if(!selected&&AXUIElementSetAttributeValue(el,kAXSelectedTextRangeAttribute,(__bridge CFTypeRef)axRange(range))!=kAXErrorSuccess)return false;
    if(!selection(el,check)||check.location!=range.location||check.length!=range.length||front()!=pid)return false;
    NSString *out=stringOf(edit.output);
    AXError err=AXUIElementSetAttributeValue(el,kAXSelectedTextAttribute,(__bridge CFTypeRef)out);
    if(err==kAXErrorAttributeUnsupported||err==kAXErrorNotImplemented||err==kAXErrorIllegalArgument){
        if(front()!=pid||IsSecureEventInputEnabled()||!selection(el,check)||check.location!=range.location||check.length!=range.length)return false;
        for(NSUInteger at=0;at<out.length;){
            UniChar u[20];NSUInteger count=MIN(20,out.length-at);
            if(CFStringIsSurrogateHighCharacter([out characterAtIndex:at+count-1])&&count>1)--count;
            [out getCharacters:u range:NSMakeRange(at,count)];
            if(front()!=pid||IsSecureEventInputEnabled())return false;
            for(bool down:{true,false}){
                CGEventRef event=CGEventCreateKeyboardEvent(nullptr,0,down);
                CGEventSetFlags(event,0);CGEventKeyboardSetUnicodeString(event,count,u);
                CGEventSetIntegerValueField(event,kCGEventSourceUserData,675432);
                CGEventPost(kCGHIDEventTap,event);CFRelease(event);
            }
            at+=count;
        }
    }else if(err!=kAXErrorSuccess)return false;
    lastEnd=range.location+out.length;
    recent.remember(pid,old,edit.output);
    switchLayout(flip::targetRussian(edit.output),edit.undo);
    return true;
}
@interface KeyFlip:NSObject<NSApplicationDelegate>
@property(strong) NSStatusItem *item;
@property(strong) NSArray<NSImage*> *icons;
@property(strong) id monitor;

@property BOOL paused;

@end
@implementation KeyFlip
-(void)drawIcon {
    self.item.button.image=self.icons[self.paused||!AXIsProcessTrusted()?1:0];
    self.item.button.toolTip=self.paused?@"keyflip · Выключено":@"keyflip · Включено";
    [self.item.button setAccessibilityLabel:self.item.button.toolTip];
}
-(void)attach {
    if(self.monitor||!AXIsProcessTrusted())return;
    self.monitor=[NSEvent addGlobalMonitorForEventsMatchingMask:NSEventMaskFlagsChanged|NSEventMaskKeyDown|NSEventMaskLeftMouseDown|NSEventMaskRightMouseDown handler:^(NSEvent *e){
        if(self.paused)return;
        if(e.CGEvent&&CGEventGetIntegerValueField(e.CGEvent,kCGEventSourceUserData)==675432)return;
        if(e.type!=NSEventTypeFlagsChanged){taps.cancel();recent={};return;}
        if((e.keyCode!=56&&e.keyCode!=60)||(e.modifierFlags&(NSEventModifierFlagOption|NSEventModifierFlagCommand|NSEventModifierFlagControl))){
            taps.cancel();return;
        }
        if(taps.shift((e.modifierFlags&NSEventModifierFlagShift)!=0,uint64_t(e.timestamp*1000)))change();
    }];
}
-(void)clicked:(id)sender {
    if(NSApp.currentEvent.type==NSEventTypeRightMouseUp||(NSApp.currentEvent.modifierFlags&NSEventModifierFlagControl)){
        NSMenu *menu=[NSMenu new];
        [menu addItemWithTitle:@"Завершить keyflip" action:@selector(terminate:) keyEquivalent:@""];
        [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0,-3) inView:self.item.button];return;
    }
    if(!AXIsProcessTrusted()){
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"]];return;
    }
    [self attach];taps.cancel();recent={};self.paused=!self.paused;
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
    if(![NSFileManager.defaultManager fileExistsAtPath:[@"~/Library/LaunchAgents/local.keyflip.login.plist" stringByExpandingTildeInPath]] &&
       [NSBundle.mainBundle.bundlePath containsString:@"/Applications/"] && SMAppService.mainAppService.status==SMAppServiceStatusNotRegistered)
        [SMAppService.mainAppService registerAndReturnError:nil];
    if(AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString*)kAXTrustedCheckOptionPrompt:@YES}))[self attach];
    else{
        [self drawIcon];self.item.button.toolTip=@"keyflip · Разрешить универсальный доступ";
        [NSTimer scheduledTimerWithTimeInterval:1 repeats:YES block:^(NSTimer *t){
            if(AXIsProcessTrusted()){[self attach];[self drawIcon];[t invalidate];}
        }];
    }
}
@end
int main(int argc,char**argv){
 @autoreleasepool {
    if(argc>1&&!strcmp(argv[1],"--self-test")){
        flip::Recent r;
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
