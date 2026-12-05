#include <bautils.h>
#include "NvgConvert.h"
#include "nvgcore.h"

// 8-bit, zero-terminated copy of a name for the decoder's "Decoded from" comment.
static void NarrowName(const TDesC& aName, TDes8& aOut)
    {
    aOut.Zero();
    for (TInt i = 0; i < aName.Length() && aOut.Length() < aOut.MaxLength() - 1; i++)
        {
        TUint c = aName[i];
        aOut.Append(TChar((c >= 0x20 && c < 0x7f) ? c : '?'));
        }
    aOut.Append(TChar(0));
    }

TInt NvgConvertFile(RFs& aFs, const TDesC& aSrc, const TDesC& aOutDir, TDes& aDst, TDes& aMessage, TInt& aWarnings)
    {
    aMessage.Zero();
    aDst.Zero();
    aWarnings = 0;

    TParse parse;
    TInt err = parse.Set(aSrc, NULL, NULL);
    if (err != KErrNone)
        {
        return err;
        }
    TPtrC outDir(parse.DriveAndPath());
    if (aOutDir.Length() > 0)
        {
        outDir.Set(aOutDir);
        }
    if (outDir.Length() + parse.Name().Length() + 4 > aDst.MaxLength())
        {
        return KErrBadName;
        }
    if (aOutDir.Length() > 0)
        {
        TRAP(err, BaflUtils::EnsurePathExistsL(aFs, aOutDir));
        if (err != KErrNone)
            {
            return err;
            }
        }

    // read the whole file
    RFile file;
    err = file.Open(aFs, aSrc, EFileRead | EFileShareReadersOnly);
    if (err != KErrNone)
        {
        return err;
        }
    TInt size = 0;
    err = file.Size(size);
    if (err != KErrNone)
        {
        file.Close();
        return err;
        }
    if (size < 0 || size > 8 * 1024 * 1024)
        {
        file.Close();
        return KErrTooBig;
        }
    HBufC8* buf = HBufC8::New(size > 0 ? size : 1);
    if (!buf)
        {
        file.Close();
        return KErrNoMemory;
        }
    TPtr8 ptr = buf->Des();
    err = file.Read(ptr);
    file.Close();
    if (err != KErrNone)
        {
        delete buf;
        return err;
        }

    // write <name>.svg into the output folder
    TFileName dst;
    dst = outDir;
    dst.Append(parse.Name());
    dst.Append(_L(".svg"));

    err = NvgConvertBuffer(aFs, buf->Ptr(), buf->Length(), parse.NameAndExt(), dst, aMessage, aWarnings);
    delete buf;
    if (err == KErrNone)
        {
        aDst = dst;
        }
    return err;
    }

TInt NvgConvertBuffer(RFs& aFs, const TUint8* aData, TInt aLen, const TDesC& aLabel, const TDesC& aDst, TDes& aMessage, TInt& aWarnings)
    {
    aMessage.Zero();
    aWarnings = 0;

    // decode (nothing in here leaves, so the destructors always run)
    TBuf8<KMaxFileName + 1> nameZ;
    NarrowName(aLabel, nameZ);

    nvg::Result* res = nvgNew<nvg::Result>();
    if (!res)
        {
        return KErrNoMemory;
        }
    bool ok = nvg::Decode(aData, (nvg_size)aLen, (const char*)nameZ.Ptr(), *res);
    aWarnings = (TInt)res->ctx.warnings.size();

    if (!ok)
        {
        TInt n = (TInt)res->ctx.error.size();
        if (n > aMessage.MaxLength())
            {
            n = aMessage.MaxLength();
            }
        aMessage.Copy(TPtrC8((const TUint8*)res->ctx.error.c_str(), n));
        nvgDel(res);
        return KErrCorrupt;
        }

    RFile out;
    TInt err = out.Replace(aFs, aDst, EFileWrite);
    if (err == KErrNone)
        {
        err = out.Write(TPtrC8((const TUint8*)res->svg.c_str(), (TInt)res->svg.size()));
        out.Close();
        }
    nvgDel(res);
    return err;
    }
