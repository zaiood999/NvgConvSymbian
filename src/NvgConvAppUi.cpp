#include <avkon.hrh>
#include <aknnotewrappers.h>
#include <akntitle.h>
#include <eikspane.h>
#include <eikmenup.h>
#include <NvgConv.rsg>
#include "NvgConvApp.h"

_LIT(KAppTitle, "NVG Converter");

void CNvgAppUi::ConstructL()
    {
    BaseConstructL(EAknEnableSkin);
    iContainer = new (ELeave) CNvgContainer;
    iContainer->ConstructL(ClientRect(), this);
    AddToStackL(iContainer);
    }

CNvgAppUi::~CNvgAppUi()
    {
    if (iContainer)
        {
        RemoveFromStack(iContainer);
        delete iContainer;
        }
    }

void CNvgAppUi::PathChangedL(const TDesC& aPath)
    {
    CEikStatusPane* sp = StatusPane();
    if (!sp)
        {
        return;
        }
    CAknTitlePane* title =
        static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
    if (aPath.Length() == 0)
        {
        title->SetTextL(KAppTitle);
        }
    else
        {
        title->SetTextL(aPath);
        }
    }

void CNvgAppUi::DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
    {
    if (aResourceId == R_NVG_OUTPUT_MENU && iContainer)
        {
        if (iContainer->AtRoot())
            {
            aMenuPane->SetItemDimmed(ENvgCmdOutHere, ETrue);
            }
        }
    if (aResourceId == R_NVG_MENU && iContainer)
        {
        if (iContainer->AtRoot())
            {
            aMenuPane->SetItemDimmed(ENvgCmdUp, ETrue);
            aMenuPane->SetItemDimmed(ENvgCmdConvertAll, ETrue);
            }
        }
    }

void CNvgAppUi::HandleResourceChangeL(TInt aType)
    {
    CAknAppUi::HandleResourceChangeL(aType);
    if (iContainer)
        {
        iContainer->SetRect(ClientRect());
        }
    }

void CNvgAppUi::HandleCommandL(TInt aCommand)
    {
    switch (aCommand)
        {
        case EAknSoftkeyBack:
            if (iContainer->AtRoot())
                {
                Exit();
                }
            else
                {
                iContainer->GoUpL();
                }
            break;
        case ENvgCmdOpen:
            iContainer->ActivateSelectedL();
            break;
        case ENvgCmdConvertAll:
            iContainer->ConvertAllL();
            break;
        case ENvgCmdShowAll:
            iContainer->ToggleShowAllL();
            break;
        case ENvgCmdUp:
            iContainer->GoUpL();
            break;
        case ENvgCmdOutSource:
            iContainer->OutputSameAsSourceL();
            break;
        case ENvgCmdOutHere:
            iContainer->OutputCurrentFolderL();
            break;
        case ENvgCmdOutDefault:
            iContainer->OutputDefaultL();
            break;
        case ENvgCmdOutType:
            iContainer->OutputTypePathL();
            break;
        case EAknSoftkeyExit:
        case EAknCmdExit:
        case EEikCmdExit:
            Exit();
            break;
        default:
            break;
        }
    }
