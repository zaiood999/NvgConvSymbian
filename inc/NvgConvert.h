#ifndef NVGCONVERT_H
#define NVGCONVERT_H

#include <e32std.h>
#include <f32file.h>

// Decode the NVG/SVGB file aSrc and write <name>.svg into aOutDir (a folder path
// ending in '\\', created if missing), or next to the source if aOutDir is empty.
// aDst receives the output path. Returns KErrNone on success, KErrCorrupt if the
// decoder rejected the file (aMessage holds the reason), or another system error.
// aWarnings is set to the number of decoder warnings.
TInt NvgConvertFile(RFs& aFs, const TDesC& aSrc, const TDesC& aOutDir, TDes& aDst, TDes& aMessage, TInt& aWarnings);

// Decode NVG/SVGB bytes already in memory and write the SVG to the file aDst (replaced if it exists).
// aLabel is only used for the decoder's "Decoded from" comment. Same return values as NvgConvertFile.
TInt NvgConvertBuffer(RFs& aFs, const TUint8* aData, TInt aLen, const TDesC& aLabel, const TDesC& aDst, TDes& aMessage, TInt& aWarnings);

#endif
