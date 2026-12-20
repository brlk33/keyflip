#import "../mac/batch-paste.h"
#include <cassert>

int main() {
    @autoreleasepool {
        NSPasteboard *p = [NSPasteboard pasteboardWithUniqueName];
        NSPasteboardItem *first=[NSPasteboardItem new], *second=[NSPasteboardItem new];
        NSData *rtf=[@"{\\rtf1 previous}" dataUsingEncoding:NSUTF8StringEncoding];
        assert([first setString:@"previous" forType:NSPasteboardTypeString]);
        assert([first setData:rtf forType:NSPasteboardTypeRTF]);
        assert([second setString:@"second" forType:NSPasteboardTypeString]);
        [p clearContents];
        assert(([p writeObjects:@[first,second]]));
        NSArray<NSPasteboardItem *> *saved=snapshotForBatchPaste(p);
        if(saved.count!=2)NSLog(@"Clipboard snapshot mismatch: captured %lu, actual items %lu; types %@", (unsigned long)saved.count, (unsigned long)p.pasteboardItems.count, [p.pasteboardItems valueForKey:@"types"]);
        assert(saved.count==2);
        const NSInteger prepared=[p prepareForNewContentsWithOptions:NSPasteboardContentsCurrentHostOnly];
        assert([p setString:@"одним действием" forType:NSPasteboardTypeString]);
        assert(prepared==p.changeCount);
        assert(restoreBatchPaste(p,prepared,saved));
        assert(p.pasteboardItems.count==2);
        assert([[p.pasteboardItems[0] dataForType:NSPasteboardTypeRTF] isEqual:rtf]);
        assert([[p.pasteboardItems[1] stringForType:NSPasteboardTypeString] isEqual:@"second"]);

        const NSInteger stale=p.changeCount;
        [p clearContents];
        assert([p setString:@"new user copy" forType:NSPasteboardTypeString]);
        assert(!restoreBatchPaste(p,stale,saved));
        assert([[p stringForType:NSPasteboardTypeString] isEqual:@"new user copy"]);

        [p clearContents];
        assert([p setData:[NSData data] forType:NSPasteboardTypePNG]);
        assert(snapshotForBatchPaste(p)==nil);
        [p clearContents];
        NSArray *empty=snapshotForBatchPaste(p);
        assert(empty&&empty.count==0);
        [p releaseGlobally];
    }
}
