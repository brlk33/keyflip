ObjC.import('Cocoa')
const icon = $.NSImage.alloc.initWithContentsOfFile('assets/keyflip.svg')
const rep = $.NSBitmapImageRep.imageRepWithData(icon.TIFFRepresentation)
rep.representationUsingTypeProperties(4,$({})).writeToFileAtomically('out/base.png',true)
