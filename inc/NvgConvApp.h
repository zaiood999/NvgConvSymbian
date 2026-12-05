#ifndef NVGCONVAPP_H
#define NVGCONVAPP_H

#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <eiklbo.h>
#include <f32file.h>
#include <badesca.h>
#include "NvgConv.hrh"

class CAknSingleStyleListBox;

const TUid KUidNvgConv = { NVGCONV_UID3 };

// ---------------------------------------------------------------------------
class MNvgPathObserver
    {
public:
    virtual void PathChangedL(const TDesC& aPath) = 0;
    };

// ---------------------------------------------------------------------------
// File browser: drives -> folders -> .nvg/.svgb files
class CNvgContainer : public CCoeControl, public MEikListBoxObserver
    {
public:
    void ConstructL(const TRect& aRect, MNvgPathObserver* aObserver);
    ~CNvgContainer();

    void ActivateSelectedL();   // open folder, or convert the selected file
    void ConvertAllL();         // convert every file in the current folder
    void GoUpL();
    void ToggleShowAllL();
    void OutputSameAsSourceL();
    void OutputCurrentFolderL();
    void OutputDefaultL();
    void OutputTypePathL();
    TBool AtRoot() const { return iPath.Length() == 0; }
    const TDesC& Path() const { return iPath; }

private: // from CCoeControl / MEikListBoxObserver
    void SizeChanged();
    TInt CountComponentControls() const;
    CCoeControl* ComponentControl(TInt aIndex) const;
    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);
    void HandleListBoxEventL(CEikListBox* aListBox, TListBoxEvent aEventType);

private:
    void LoadDirL(const TDesC& aPath);
    void NavigateL(const TDesC& aPath);
    void ConvertOneL(const TDesC& aFileName);
    void ConvertArchiveL(const TDesC& aSrc);   // .zip or .mif: convert everything inside
    void SetOutputDirL(const TDesC& aDir);   // empty = next to the source file
    TBool IsNvgName(const TDesC& aName) const;
    void ShowInfoL(const TDesC& aText);
    void ShowErrorL(const TDesC& aText);
    TPtrC ItemText(TInt aIndex) const;   // text without the leading tab

private:
    RFs iFs;
    CAknSingleStyleListBox* iListBox;
    CDesCArray* iItems;          // owned by the list box model
    TFileName iPath;             // empty = drive list, otherwise ends with '\'
    TBool iShowAll;
    TFileName iOutputDir;        // empty = next to the source file, else ends with '\'
    MNvgPathObserver* iObserver;
    };

// ---------------------------------------------------------------------------
class CNvgAppUi : public CAknAppUi, public MNvgPathObserver
    {
public:
    void ConstructL();
    ~CNvgAppUi();

private: // from CAknAppUi
    void HandleCommandL(TInt aCommand);
    void HandleResourceChangeL(TInt aType);
    void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane);
    // from MNvgPathObserver
    void PathChangedL(const TDesC& aPath);

private:
    CNvgContainer* iContainer;
    };

// ---------------------------------------------------------------------------
class CNvgDocument : public CAknDocument
    {
public:
    CNvgDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
    CEikAppUi* CreateAppUiL();
    };

// ---------------------------------------------------------------------------
class CNvgApp : public CAknApplication
    {
private:
    CApaDocument* CreateDocumentL();
    TUid AppDllUid() const;
    };

#endif
