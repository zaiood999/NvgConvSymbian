#include <aknlists.h>
#include <aknnotewrappers.h>
#include <avkon.hrh>
#include <eiklbx.h>
#include <aknquerydialog.h>
#include <bautils.h>
#include <NvgConv.rsg>
#include "NvgConvApp.h"
#include "NvgConvert.h"
#include "NvgArchive.h"
#include "NvgSettings.h"

_LIT(KTab, "\t");
_LIT(KBackslash, "\\");
_LIT(KDriveTail, ":\\");
_LIT(KNoFiles, "\t<no files>");
_LIT(KExtNvg, ".nvg");
_LIT(KExtSvgb, ".svgb");

void CNvgContainer::ConstructL(const TRect& aRect, MNvgPathObserver* aObserver)
    {
    iObserver = aObserver;
    CreateWindowL();
    User::LeaveIfError(iFs.Connect());
    if (!NvgLoadOutputDir(iFs, iOutputDir))
        {
        NvgDefaultOutputDir(iFs, iOutputDir);
        }

    iListBox = new (ELeave) CAknSingleStyleListBox;
    iListBox->SetContainerWindowL(*this);
    iListBox->ConstructL(this, EAknListBoxSelectionList);

    // The model owns the item array from here on (no leave in between).
    iItems = new (ELeave) CDesCArrayFlat(8);
    iListBox->Model()->SetItemTextArray(iItems);
    iListBox->Model()->SetOwnershipType(ELbmOwnsItemArray);

    iListBox->CreateScrollBarFrameL(ETrue);
    iListBox->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff,
                                                        CEikScrollBarFrame::EAuto);
    iListBox->SetListBoxObserver(this);

    SetRect(aRect);
    iListBox->SetFocus(ETrue);
    ActivateL();

    LoadDirL(KNullDesC);
    }

CNvgContainer::~CNvgContainer()
    {
    delete iListBox;     // also deletes iItems
    iFs.Close();
    }

void CNvgContainer::SizeChanged()
    {
    if (iListBox)
        {
        iListBox->SetRect(Rect());
        }
    }

TInt CNvgContainer::CountComponentControls() const
    {
    return iListBox ? 1 : 0;
    }

CCoeControl* CNvgContainer::ComponentControl(TInt /*aIndex*/) const
    {
    return iListBox;
    }

TKeyResponse CNvgContainer::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
    if (aType == EEventKey && aKeyEvent.iCode == EKeyBackspace)   // "C" key = up one level
        {
        GoUpL();
        return EKeyWasConsumed;
        }
    if (iListBox)
        {
        return iListBox->OfferKeyEventL(aKeyEvent, aType);
        }
    return EKeyWasNotConsumed;
    }

void CNvgContainer::HandleListBoxEventL(CEikListBox* /*aListBox*/, TListBoxEvent aEventType)
    {
    if (aEventType == EEventEnterKeyPressed || aEventType == EEventItemDoubleClicked)
        {
        ActivateSelectedL();
        }
    }

// ---------------------------------------------------------------------------

TBool CNvgContainer::IsNvgName(const TDesC& aName) const
    {
    TParse parse;
    if (parse.Set(aName, NULL, NULL) != KErrNone)
        {
        return EFalse;
        }
    TPtrC ext = parse.Ext();
    return ext.CompareF(KExtNvg) == 0 || ext.CompareF(KExtSvgb) == 0 || NvgIsArchiveName(aName);   // .zip / .mif are listed too
    }

TPtrC CNvgContainer::ItemText(TInt aIndex) const
    {
    TPtrC text = iItems->MdcaPoint(aIndex);
    if (text.Length() > 0 && text[0] == '\t')
        {
        return text.Mid(1);
        }
    return text;
    }

void CNvgContainer::LoadDirL(const TDesC& aPath)
    {
    CDir* dir = NULL;
    TDriveList drives;
    if (aPath.Length() == 0)
        {
        User::LeaveIfError(iFs.DriveList(drives));
        }
    else
        {
        User::LeaveIfError(iFs.GetDir(aPath, KEntryAttNormal | KEntryAttDir,
                                      ESortByName | EDirsFirst, dir));
        CleanupStack::PushL(dir);
        }

    iItems->Reset();
    TBuf<KMaxFileName + 3> text;
    if (aPath.Length() == 0)
        {
        for (TInt d = 0; d < KMaxDrives; d++)
            {
            if (drives[d])
                {
                text.Copy(KTab);
                text.Append(TChar('A' + d));
                text.Append(KDriveTail);
                iItems->AppendL(text);
                }
            }
        }
    else
        {
        for (TInt i = 0; i < dir->Count(); i++)
            {
            const TEntry& e = (*dir)[i];
            if (e.IsDir())
                {
                text.Copy(KTab);
                text.Append(e.iName);
                text.Append(KBackslash);
                iItems->AppendL(text);
                }
            else if (iShowAll || IsNvgName(e.iName))
                {
                text.Copy(KTab);
                text.Append(e.iName);
                iItems->AppendL(text);
                }
            }
        CleanupStack::PopAndDestroy(dir);
        }
    if (iItems->MdcaCount() == 0)
        {
        iItems->AppendL(KNoFiles);
        }

    iPath = aPath;
    iListBox->HandleItemRemovalL();
    iListBox->HandleItemAdditionL();
    iListBox->SetCurrentItemIndex(0);
    iListBox->DrawNow();
    if (iObserver)
        {
        iObserver->PathChangedL(iPath);
        }
    }

void CNvgContainer::NavigateL(const TDesC& aPath)
    {
    TRAPD(err, LoadDirL(aPath));
    if (err != KErrNone)
        {
        TBuf<64> msg;
        msg.Format(_L("Cannot open folder (%d)"), err);
        ShowErrorL(msg);
        }
    }

void CNvgContainer::GoUpL()
    {
    if (iPath.Length() == 0)
        {
        return;
        }
    TParse parse;
    TFileName parent;
    if (parse.Set(iPath, NULL, NULL) == KErrNone && parse.PopDir() == KErrNone)
        {
        parent = parse.DriveAndPath();
        }
    // at a drive root: parent stays empty = drive list
    NavigateL(parent);
    }

void CNvgContainer::ToggleShowAllL()
    {
    iShowAll = !iShowAll;
    if (iPath.Length() > 0)
        {
        NavigateL(iPath);
        }
    }

void CNvgContainer::ActivateSelectedL()
    {
    TInt index = iListBox->CurrentItemIndex();
    if (index < 0 || index >= iItems->MdcaCount())
        {
        return;
        }
    TPtrC text = ItemText(index);
    if (text.Length() == 0 || text[0] == '<')
        {
        return;
        }
    if (text[text.Length() - 1] == '\\')
        {
        TFileName next;
        if (iPath.Length() + text.Length() > next.MaxLength())
            {
            ShowErrorL(_L("Path too long"));
            return;
            }
        next = iPath;
        next.Append(text);
        NavigateL(next);
        }
    else
        {
        ConvertOneL(text);
        }
    }

void CNvgContainer::ConvertOneL(const TDesC& aFileName)
    {
    TFileName src;
    if (iPath.Length() + aFileName.Length() > src.MaxLength())
        {
        ShowErrorL(_L("Path too long"));
        return;
        }
    src = iPath;
    src.Append(aFileName);

    if (NvgIsArchiveName(aFileName))
        {
        ConvertArchiveL(src);
        return;
        }

    TFileName dst;
    TBuf<200> reason;
    TInt warnings = 0;
    TInt err = NvgConvertFile(iFs, src, iOutputDir, dst, reason, warnings);
    if (err == KErrNone)
        {
        TParse parse;
        parse.Set(dst, NULL, NULL);
        TBuf<KMaxFileName + 64> msg;
        msg.Copy(_L("Saved "));
        msg.Append(parse.NameAndExt());
        if (iOutputDir.Length() > 0)
            {
            msg.Append(_L(" to "));
            msg.Append(iOutputDir);
            }
        if (warnings > 0)
            {
            msg.AppendFormat(_L(" (%d warnings)"), warnings);
            }
        ShowInfoL(msg);
        }
    else if (err == KErrCorrupt)
        {
        ShowErrorL(reason);
        }
    else
        {
        TBuf<64> msg;
        msg.Format(_L("Error %d"), err);
        ShowErrorL(msg);
        }
    }

void CNvgContainer::ConvertArchiveL(const TDesC& aSrc)
    {
    TInt ok = 0;
    TInt failed = 0;
    TBuf<200> note;
    TInt err = NvgConvertArchive(iFs, aSrc, iOutputDir, ok, failed, note);
    if (err == KErrCorrupt)
        {
        ShowErrorL(note);
        }
    else if (err != KErrNone)
        {
        TBuf<64> msg;
        msg.Format(_L("Error %d"), err);
        ShowErrorL(msg);
        }
    else if (ok == 0 && failed == 0)
        {
        ShowErrorL(note);
        }
    else
        {
        TParse parse;
        parse.Set(aSrc, NULL, NULL);
        TBuf<KMaxFileName + 64> msg;
        msg.Format(_L("Converted %d, failed %d"), ok, failed);
        msg.Append(_L(" -> "));
        msg.Append(iOutputDir.Length() > 0 ? iOutputDir.Left(80) : parse.Path().Left(80));
        msg.Append(parse.Name().Left(40));
        msg.Append(_L("\\"));
        if (failed > 0 && note.Length() > 0)
            {
            ShowInfoL(msg);
            ShowErrorL(note);
            }
        else
            {
            ShowInfoL(msg);
            }
        }
    }

void CNvgContainer::ConvertAllL()
    {
    if (iPath.Length() == 0)
        {
        return;
        }
    TInt ok = 0;
    TInt failed = 0;
    TInt count = iItems->MdcaCount();
    for (TInt i = 0; i < count; i++)
        {
        TPtrC text = ItemText(i);
        if (text.Length() == 0 || text[0] == '<' || text[text.Length() - 1] == '\\')
            {
            continue;
            }
        if (!IsNvgName(text))
            {
            continue;   // "show all files" lists other files too; only convert NVG/SVGB names
            }
        TFileName src;
        if (iPath.Length() + text.Length() > src.MaxLength())
            {
            failed++;
            continue;
            }
        src = iPath;
        src.Append(text);
        if (NvgIsArchiveName(text))
            {
            TInt a = 0;
            TInt b = 0;
            TBuf<200> note;
            if (NvgConvertArchive(iFs, src, iOutputDir, a, b, note) == KErrNone)
                {
                ok += a;
                failed += b;
                }
            else
                {
                failed++;
                }
            continue;
            }
        TFileName dst;
        TBuf<200> reason;
        TInt warnings = 0;
        if (NvgConvertFile(iFs, src, iOutputDir, dst, reason, warnings) == KErrNone)
            {
            ok++;
            }
        else
            {
            failed++;
            }
        }
    TBuf<64> msg;
    msg.Format(_L("Converted %d, failed %d"), ok, failed);
    ShowInfoL(msg);
    }

void CNvgContainer::ShowInfoL(const TDesC& aText)
    {
    CAknInformationNote* note = new (ELeave) CAknInformationNote;
    note->ExecuteLD(aText);
    }

void CNvgContainer::ShowErrorL(const TDesC& aText)
    {
    CAknErrorNote* note = new (ELeave) CAknErrorNote;
    note->ExecuteLD(aText);
    }

// ---------------------------------------------------------------------------
// Output folder setting

void CNvgContainer::SetOutputDirL(const TDesC& aDir)
    {
    TFileName dir;
    if (aDir.Length() > dir.MaxLength() - 1)
        {
        ShowErrorL(_L("Path too long"));
        return;
        }
    dir = aDir;
    if (dir.Length() > 0)
        {
        TParse parse;
        if (parse.Set(dir, NULL, NULL) != KErrNone || !parse.DrivePresent())
            {
            ShowErrorL(_L("Use a full path like E:\\nvgdecoder\\"));
            return;
            }
        if (dir[dir.Length() - 1] != '\\')
            {
            dir.Append(TChar('\\'));
            }
        TInt err = KErrNone;
        TRAP(err, BaflUtils::EnsurePathExistsL(iFs, dir));
        if (err != KErrNone)
            {
            TBuf<64> msg;
            msg.Format(_L("Cannot create folder (%d)"), err);
            ShowErrorL(msg);
            return;
            }
        }
    iOutputDir = dir;
    NvgSaveOutputDir(iFs, iOutputDir);   // a failed save only loses the setting after exit

    TBuf<KMaxFileName + 32> msg;
    if (iOutputDir.Length() > 0)
        {
        msg.Copy(_L("Output: "));
        msg.Append(iOutputDir);
        }
    else
        {
        msg.Copy(_L("Output: next to source file"));
        }
    ShowInfoL(msg);
    }

void CNvgContainer::OutputSameAsSourceL()
    {
    SetOutputDirL(KNullDesC);
    }

void CNvgContainer::OutputCurrentFolderL()
    {
    if (iPath.Length() == 0)
        {
        ShowErrorL(_L("Open a folder first"));
        return;
        }
    SetOutputDirL(iPath);
    }

void CNvgContainer::OutputDefaultL()
    {
    TFileName dir;
    NvgDefaultOutputDir(iFs, dir);
    SetOutputDirL(dir);
    }

void CNvgContainer::OutputTypePathL()
    {
    TFileName buf;
    if (iOutputDir.Length() > 0)
        {
        buf = iOutputDir;
        }
    else
        {
        NvgDefaultOutputDir(iFs, buf);
        }
    CAknTextQueryDialog* dlg = CAknTextQueryDialog::NewL(buf);
    dlg->SetMaxLength(250);
    if (dlg->ExecuteLD(R_NVG_PATH_QUERY))
        {
        SetOutputDirL(buf);
        }
    }
