ObjC.import('Cocoa')
let icon=$.NSImage.alloc.initWithContentsOfFile('assets/keyflip.svg')
let rep=$.NSBitmapImageRep.imageRepWithData(icon.TIFFRepresentation)
rep.representationUsingTypeProperties(4,$({})).writeToFileAtomically('out/base.png',true)
