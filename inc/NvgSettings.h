#ifndef NVGSETTINGS_H
#define NVGSETTINGS_H

#include <e32std.h>
#include <f32file.h>

// The output folder setting is kept in <private dir>\settings.ini on C:.
// An empty folder means "write next to the source file".

// Default folder: "nvgdecoder" on E: if there is an E: drive, otherwise under C:\data
void NvgDefaultOutputDir(RFs& aFs, TDes& aDir);

// ETrue if a saved setting exists (aDir may then be empty = next to source)
TBool NvgLoadOutputDir(RFs& aFs, TDes& aDir);

TInt NvgSaveOutputDir(RFs& aFs, const TDesC& aDir);

#endif
