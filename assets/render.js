ObjC.import('Cocoa')
function render(path, output) {
    const icon = $.NSImage.alloc.initWithContentsOfFile(path)
    const rep = $.NSBitmapImageRep.imageRepWithData(icon.TIFFRepresentation)
    rep.representationUsingTypeProperties(4,$({})).writeToFileAtomically(output,true)
}
render('assets/keyflip.svg','out/base.png')
// A narrow contrasting edge only for files displayed over unknown wallpaper.
const src = ObjC.unwrap($.NSString.stringWithContentsOfFileEncodingError('assets/keyflip.svg', $.NSUTF8StringEncoding, null))
for (let width of [5, 11]) {
    const svg = src.replace('<path ', '<path stroke="#faf9f5" stroke-linejoin="round" stroke-width="'+width+'" ')
    $(svg).writeToFileAtomicallyEncodingError('out/edge.svg',true,$.NSUTF8StringEncoding,null)
    render('out/edge.svg','out/edge'+width+'.png')
}
