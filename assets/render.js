ObjC.import('Cocoa')
function render(source, dest) {
    const icon = $.NSImage.alloc.initWithContentsOfFile(source)
    const rep = $.NSBitmapImageRep.imageRepWithData(icon.TIFFRepresentation)
    rep.representationUsingTypeProperties(4,$({})).writeToFileAtomically(dest,true)
}

// Use exactly the tray letter, with more space on the right for the caret.
const tray = ObjC.unwrap($.NSString.stringWithContentsOfFileEncodingError('assets/tray.svg', $.NSUTF8StringEncoding, null))
const logo = tray.replace('0 0 128 128', '0 0 160 160')
    .replace('<path ', '<path transform="translate(4 16)" ')
    .replace('</svg>', '  <rect x="129" y="12" width="10" height="136" rx="5" fill="#202020"/>\n</svg>')
$(logo).writeToFileAtomicallyEncodingError('assets/keyflip.svg',true,$.NSUTF8StringEncoding,null)
render('assets/keyflip.svg','out/base.png')
render('assets/tray.svg','out/letter.png')
