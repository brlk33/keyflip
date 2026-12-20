#pragma once
#import <AppKit/AppKit.h>

// Don't take over the clipboard if the user copied an image, a file or
// application-private data. Fetch only small, standard text representations.
static NSArray<NSPasteboardItem *> *snapshotForBatchPaste(NSPasteboard *board) {
    constexpr NSUInteger budget = 1024 * 1024;
    NSUInteger total = 0;
    NSArray<NSPasteboardItem *> *items = board.pasteboardItems;
    if (items.count > 16 || (!items.count && board.types.count)) return nil;
    NSMutableArray<NSPasteboardItem *> *copies = [NSMutableArray array];
    for (NSPasteboardItem *item in items) {
        NSPasteboardItem *copy = [NSPasteboardItem new];
        if (!item.types.count) return nil;
        for (NSPasteboardType type in item.types) {
            if (![type isEqual:NSPasteboardTypeString] && ![type isEqual:NSPasteboardTypeRTF] &&
                ![type isEqual:NSPasteboardTypeHTML] &&
                ![type isEqual:@"public.utf16-plain-text"] &&
                ![type isEqual:@"public.utf16-external-plain-text"] &&
                ![type isEqual:@"com.apple.traditional-mac-plain-text"]) return nil;
            NSData *data = [item dataForType:type];
            if (!data || data.length > budget - total || ![copy setData:data forType:type]) return nil;
            total += data.length;
        }
        [copies addObject:copy];
    }
    return copies;
}
static bool restoreBatchPaste(NSPasteboard *board, NSInteger owner,
                              NSArray<NSPasteboardItem *> *previous) {
    if (board.changeCount != owner) return false;
    [board clearContents];
    return !previous.count || [board writeObjects:previous];
}
