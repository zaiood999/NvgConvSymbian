#include <bautils.h>
#include "NvgArchive.h"
#include "NvgConvert.h"
#include "nvgzip.h"

_LIT(KExtZip, ".zip");
_LIT(KExtMif, ".mif");

static const TInt KMaxMifSize = 8 * 1024 * 1024;

TBool NvgIsArchiveName(const TDesC& aName)
    {
    TParse parse;
    if (parse.Set(aName, NULL, NULL) != KErrNone)
        {
        return EFalse;
        }
    TPtrC ext = parse.Ext();
    return ext.CompareF(KExtZip) == 0 || ext.CompareF(KExtMif) == 0;
    }

// ---------------------------------------------------------------------------
// ZIP bytes straight from an open file

class TNvgFileSource : public nvg::ZipSource
    {
public:
    TNvgFileSource(RFile& aFile, TInt aSize) : iFile(aFile), iSize(aSize) {}
    virtual bool read(nvg_size aPos, unsigned char* aBuf, nvg_size aCount)
        {
        if (aCount == 0)
            {
            return true;
            }
        TPtr8 p(aBuf, 0, (TInt)aCount);
        TInt err = iFile.Read((TInt)aPos, p, (TInt)aCount);
        return err == KErrNone && p.Length() == (TInt)aCount;
        }
    virtual nvg_size size()
        {
        return (nvg_size)iSize;
        }
private:
    RFile& iFile;
    TInt iSize;
    };

// ---------------------------------------------------------------------------

static void SetMessage(TDes& aMessage, const char* aText, TInt aLen)
    {
    TInt n = aLen;
    if (n > aMessage.MaxLength())
        {
        n = aMessage.MaxLength();
        }
    aMessage.Copy(TPtrC8((const TUint8*)aText, n));
    }

// "<outDir><archive name>\" - created later, when the first icon is written
static TInt MakeOutDir(const TDesC& aSrc, const TDesC& aOutDir, TFileName& aDir)
    {
    TParse parse;
    TInt err = parse.Set(aSrc, NULL, NULL);
    if (err != KErrNone)
        {
        return err;
        }
    if (aOutDir.Length() > 0)
        {
        aDir = aOutDir;
        }
    else
        {
        aDir = parse.DriveAndPath();
        }
    // leave room for the file names written into the folder
    if (aDir.Length() + parse.Name().Length() + 1 + 40 > aDir.MaxLength())
        {
        return KErrBadName;
        }
    aDir.Append(parse.Name());
    aDir.Append(TChar('\\'));
    return KErrNone;
    }

static TInt EnsureDir(RFs& aFs, const TDesC& aDir)
    {
    TInt err = KErrNone;
    TRAP(err, BaflUtils::EnsurePathExistsL(aFs, aDir));
    return err;
    }

// ZIP entry path -> file name without extension ("icons/a.nvg" -> "icons_a"); false if not .nvg/.svgb
static TBool EntryToName(const nvg::Str& aEntry, TDes& aName)
    {
    aName.Zero();
    TInt len = (TInt)aEntry.size();
    const char* p = aEntry.c_str();
    TInt dot = -1;
    for (TInt i = len - 1; i >= 0; i--)
        {
        if (p[i] == '/' || p[i] == '\\')
            {
            break;
            }
        if (p[i] == '.')
            {
            dot = i;
            break;
            }
        }
    if (dot < 0)
        {
        return EFalse;
        }
    TInt extLen = len - dot - 1;
    TBool isNvg = extLen == 3 && (p[dot + 1] | 0x20) == 'n' && (p[dot + 2] | 0x20) == 'v' && (p[dot + 3] | 0x20) == 'g';
    TBool isSvgb = extLen == 4 && (p[dot + 1] | 0x20) == 's' && (p[dot + 2] | 0x20) == 'v' &&
                   (p[dot + 3] | 0x20) == 'g' && (p[dot + 4] | 0x20) == 'b';
    if (!isNvg && !isSvgb)
        {
        return EFalse;
        }
    for (TInt i = 0; i < dot && aName.Length() < aName.MaxLength(); i++)
        {
        TUint c = (TUint8)p[i];
        if (c < 0x20 || c >= 0x7f || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            {
            c = '_';
            }
        if (c == '/' || c == '\\')
            {
            c = '_';
            }
        aName.Append(TChar(c));
        }
    if (aName.Length() == 0)
        {
        aName.Copy(_L("icon"));
        }
    return ETrue;
    }

static TInt ConvertZip(RFs& aFs, const TDesC& aSrc, const TDesC& aDir, TInt& aOk, TInt& aFailed, TDes& aMessage)
    {
    RFile file;
    TInt err = file.Open(aFs, aSrc, EFileRead | EFileShareReadersOnly);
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

    TBool dirReady = EFalse;
    TInt result = KErrNone;
    {   // the reader and all its buffers are gone before the file is closed (nothing in here leaves)
    TNvgFileSource source(file, size);
    nvg::ZipReader zip(&source);
    nvg::Str zerr;
    if (!zip.open(zerr))
        {
        SetMessage(aMessage, zerr.c_str(), (TInt)zerr.size());
        result = KErrCorrupt;
        }
    else
        {
        TInt found = 0;
        for (nvg_size i = 0; i < zip.count(); i++)
            {
            if (zip.isDir(i))
                {
                continue;
                }
            nvg::Str entry;
            zip.name(i, entry);
            TFileName base;
            if (!EntryToName(entry, base))
                {
                continue;
                }
            found++;
            if (!dirReady)
                {
                err = EnsureDir(aFs, aDir);
                if (err != KErrNone)
                    {
                    result = err;
                    break;
                    }
                dirReady = ETrue;
                }
            // keep the whole path inside TFileName
            TInt room = base.MaxLength() - aDir.Length() - 4;
            if (base.Length() > room)
                {
                base.SetLength(room > 0 ? room : 0);
                }
            TFileName dst;
            dst = aDir;
            dst.Append(base);
            dst.Append(_L(".svg"));

            nvg::Str data;
            nvg::Str xerr;
            if (!zip.extract(i, data, xerr))
                {
                aFailed++;
                SetMessage(aMessage, xerr.c_str(), (TInt)xerr.size());
                continue;
                }
            TBuf<200> reason;
            TInt warnings = 0;
            TFileName label;
            label.Copy(base);
            if (NvgConvertBuffer(aFs, (const TUint8*)data.c_str(), (TInt)data.size(), label, dst, reason, warnings) == KErrNone)
                {
                aOk++;
                }
            else
                {
                aFailed++;
                if (reason.Length() > 0)
                    {
                    aMessage.Copy(reason.Left(aMessage.MaxLength()));
                    }
                }
            }
        if (result == KErrNone && found == 0)
            {
            aMessage.Copy(_L("No .nvg or .svgb files in the ZIP"));
            }
        }
    }
    file.Close();
    return result;
    }

static TInt ConvertMif(RFs& aFs, const TDesC& aSrc, const TDesC& aDir, TInt& aOk, TInt& aFailed, TDes& aMessage)
    {
    RFile file;
    TInt err = file.Open(aFs, aSrc, EFileRead | EFileShareReadersOnly);
    if (err != KErrNone)
        {
        return err;
        }
    TInt size = 0;
    err = file.Size(size);
    if (err != KErrNone || size < 0 || size > KMaxMifSize)
        {
        file.Close();
        return err != KErrNone ? err : KErrTooBig;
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

    TParse parse;
    parse.Set(aSrc, NULL, NULL);
    TInt result = KErrNone;
    {   // nothing in here leaves
    nvg::Arr<nvg_size> offs;
    const unsigned char* data = buf->Ptr();
    nvg_size total = (nvg_size)buf->Length();
    nvg::FindEmbedded(data, total, offs);
    if (offs.size() == 0)
        {
        aMessage.Copy(_L("No NVG/SVGB icons found in the MIF"));
        }
    else
        {
        err = EnsureDir(aFs, aDir);
        if (err != KErrNone)
            {
            result = err;
            }
        else
            {
            for (nvg_size k = 0; k < offs.size(); k++)
                {
                nvg_size start = offs[k];
                nvg_size end = (k + 1 < offs.size()) ? offs[k + 1] : total;

                TFileName base;
                base.Copy(parse.Name().Left(base.MaxLength() - aDir.Length() - 16 > 0 ?
                                            base.MaxLength() - aDir.Length() - 16 : 0));
                base.Append(TChar('_'));
                if (k + 1 < 10)
                    {
                    base.Append(TChar('0'));
                    }
                base.AppendNum((TInt)(k + 1));
                TFileName dst;
                dst = aDir;
                dst.Append(base);
                dst.Append(_L(".svg"));

                TBuf<200> reason;
                TInt warnings = 0;
                if (NvgConvertBuffer(aFs, data + start, (TInt)(end - start), base, dst, reason, warnings) == KErrNone)
                    {
                    aOk++;
                    }
                else
                    {
                    aFailed++;
                    }
                }
            }
        }
    }
    delete buf;
    return result;
    }

TInt NvgConvertArchive(RFs& aFs, const TDesC& aSrc, const TDesC& aOutDir, TInt& aOk, TInt& aFailed, TDes& aMessage)
    {
    aOk = 0;
    aFailed = 0;
    aMessage.Zero();

    TFileName dir;
    TInt err = MakeOutDir(aSrc, aOutDir, dir);
    if (err != KErrNone)
        {
        return err;
        }
    TParse parse;
    parse.Set(aSrc, NULL, NULL);
    if (parse.Ext().CompareF(KExtMif) == 0)
        {
        return ConvertMif(aFs, aSrc, dir, aOk, aFailed, aMessage);
        }
    return ConvertZip(aFs, aSrc, dir, aOk, aFailed, aMessage);
    }
