#include "NvgSettings.h"

_LIT(KIniName, "settings.ini");
_LIT(KDriveC, "C:");
_LIT(KDefaultE, "E:\\nvgdecoder\\");
_LIT(KDefaultC, "C:\\data\\nvgdecoder\\");

static TInt IniPath(RFs& aFs, TDes& aPath)
    {
    TFileName priv;
    TInt err = aFs.PrivatePath(priv);
    if (err != KErrNone)
        {
        return err;
        }
    aPath.Copy(KDriveC);
    aPath.Append(priv);
    aPath.Append(KIniName);
    return KErrNone;
    }

void NvgDefaultOutputDir(RFs& aFs, TDes& aDir)
    {
    TDriveList list;
    if (aFs.DriveList(list) == KErrNone && list[EDriveE])
        {
        aDir.Copy(KDefaultE);
        }
    else
        {
        aDir.Copy(KDefaultC);
        }
    }

TBool NvgLoadOutputDir(RFs& aFs, TDes& aDir)
    {
    TFileName path;
    if (IniPath(aFs, path) != KErrNone)
        {
        return EFalse;
        }
    RFile file;
    if (file.Open(aFs, path, EFileRead | EFileShareReadersOnly) != KErrNone)
        {
        return EFalse;
        }
    TPtr8 raw((TUint8*)aDir.Ptr(), 0, aDir.MaxSize());
    TInt err = file.Read(raw);
    file.Close();
    if (err != KErrNone)
        {
        return EFalse;
        }
    aDir.SetLength(raw.Length() / 2);
    return ETrue;
    }

TInt NvgSaveOutputDir(RFs& aFs, const TDesC& aDir)
    {
    TInt err = aFs.CreatePrivatePath(EDriveC);
    if (err != KErrNone && err != KErrAlreadyExists)
        {
        return err;
        }
    TFileName path;
    err = IniPath(aFs, path);
    if (err != KErrNone)
        {
        return err;
        }
    RFile file;
    err = file.Replace(aFs, path, EFileWrite);
    if (err != KErrNone)
        {
        return err;
        }
    err = file.Write(TPtrC8((const TUint8*)aDir.Ptr(), aDir.Size()));
    file.Close();
    return err;
    }
