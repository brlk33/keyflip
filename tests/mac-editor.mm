// Local AppKit integration: never start the production delegate, send events
// to other processes, or use the system pasteboard. This is not a TCC test.
#define main keyflipApplicationMain
#include "../mac/main.mm"
#undef main
#include <cassert>

static void exercise(NSTextView *editor, NSString *input, NSString *output,
                     NSRange initial, bool paste){
    editor.string=input;
    editor.selectedRange=initial;
    const bool selected=initial.length!=0;
    NSRange scope=selected?initial:NSMakeRange(0,initial.location);
    auto text=units([input substringWithRange:scope]);
    flip::Recent state;
    auto edit=manualPlan(state,1,text,selected,false);
    assert(edit.length);
    NSRange target=NSMakeRange(NSMaxRange(scope)-edit.length,edit.length);
    auto old=text.substr(text.size()-edit.length);
    [editor setAccessibilitySelectedTextRange:target];
    auto range=CFRangeMake(target.location,target.length);
    assert(matchesSelection(range,range,editor.accessibilitySelectedText,stringOf(old)));
    if(paste){
        NSPasteboard *board=[NSPasteboard pasteboardWithUniqueName];
        [board clearContents];
        [board setString:@"test data" forType:NSPasteboardTypeString];
        auto saved=snapshotForBatchPaste(board);
        auto owner=[board prepareForNewContentsWithOptions:NSPasteboardContentsCurrentHostOnly];
        assert([board setString:stringOf(edit.output) forType:NSPasteboardTypeString]);
        assert([editor readSelectionFromPasteboard:board type:NSPasteboardTypeString]);
        assert(restoreBatchPaste(board,owner,saved));
        assert([[board stringForType:NSPasteboardTypeString] isEqual:@"test data"]);
        [board releaseGlobally];
    }else{
        [editor setAccessibilitySelectedText:stringOf(edit.output)];
    }
    assert([editor.string isEqual:output]);
    assert(NSEqualRanges(editor.selectedRange,NSMakeRange(NSMaxRange(target),0)));
    state.remember(1,old,edit.output);
    auto prefix=units([editor.string substringToIndex:NSMaxRange(target)]);
    assert(!state.plan(2,prefix).undo);
    auto undo=state.plan(1,prefix);
    assert(undo.undo&&undo.length==target.length);
    [editor setAccessibilitySelectedTextRange:target];
    [editor setAccessibilitySelectedText:stringOf(undo.output)];
    assert([editor.string isEqual:input]);
    prefix.back()=L'#';
    assert(!state.plan(1,prefix).undo);
}

int main(){
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,500,130)
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        NSTextView *editor=[[NSTextView alloc] initWithFrame:window.contentView.bounds];
        [window.contentView addSubview:editor];
        [window makeFirstResponder:editor];
        NSTextView *other=[NSTextView new];
        NSSecureTextField *secret=[NSSecureTextField new];
        assert(currentTarget(editor,editor,editGeneration));
        assert(!currentTarget(editor,other,editGeneration));
        assert(!currentTarget(editor,nil,editGeneration));
        [window.contentView addSubview:secret];
        assert(protectedField(secret.accessibilityRole,secret.accessibilitySubrole));
        assert(protectedField(NSAccessibilityTextFieldRole,NSAccessibilitySecureTextFieldSubrole));
        assert(!protectedField(editor.accessibilityRole,editor.accessibilitySubrole));
        auto pending=editGeneration++;
        assert(!currentTarget(editor,editor,pending));
        for(bool paste:{false,true}){
            exercise(editor,@"ghbdtn",@"привет",NSMakeRange(6,0),paste);
            exercise(editor,@"🙂 ghbdtn end",@"🙂 привет end",NSMakeRange(3,6),paste);
            NSString *longText=@"🙂 руддщ привет ghbdtn   и j,yjdb yf нашем сайте и dtplt";
            exercise(editor,longText,@"🙂 hello привет привет   и обнови на нашем сайте и везде",
                     NSMakeRange(longText.length,0),paste);
            auto words=[@"" stringByPaddingToLength:1024 withString:@"ghbdtn  " startingAtIndex:0];
            auto expected=[@"" stringByPaddingToLength:1024 withString:@"привет  " startingAtIndex:0];
            exercise(editor,words,expected,NSMakeRange(0,words.length),paste);
        }
        editor.string=@"ghbdtn";
        [editor.textStorage addAttribute:NSForegroundColorAttributeName value:NSColor.redColor range:NSMakeRange(0,2)];
        assert(!uniformText(editor.textStorage));
        assert(uniformText([[NSAttributedString alloc] initWithString:@"ghbdtn"]));
        assert(!uniformText([[NSAttributedString alloc] initWithString:@"url" attributes:@{NSLinkAttributeName:@"https://example.org"}]));
    }
}
