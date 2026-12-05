#ifndef NVGARCHIVE_H
#define NVGARCHIVE_H

#include <e32std.h>
#include <f32file.h>

// ETrue for .zip and .mif file names
TBool NvgIsArchiveName(const TDesC& aName);

// Convert every NVG/SVGB file inside a ZIP, or every NVG/SVGB icon embedded in a MIF.
// The SVGs go into a folder named after the archive: <aOutDir><archive name>\ or, if aOutDir
// is empty, <archive folder><archive name>\.
// aOk / aFailed receive the number of icons converted / not converted.
// Returns KErrNone if the archive was processed (aMessage then holds a note if nothing was found),
// KErrCorrupt if it could not be read as an archive (aMessage holds the reason), or a system error.
TInt NvgConvertArchive(RFs& aFs, const TDesC& aSrc, const TDesC& aOutDir, TInt& aOk, TInt& aFailed, TDes& aMessage);

#endif
