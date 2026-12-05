#include <eikstart.h>
#include "NvgConvApp.h"

TUid CNvgApp::AppDllUid() const
    {
    return KUidNvgConv;
    }

CApaDocument* CNvgApp::CreateDocumentL()
    {
    return new (ELeave) CNvgDocument(*this);
    }

CEikAppUi* CNvgDocument::CreateAppUiL()
    {
    return new (ELeave) CNvgAppUi;
    }

LOCAL_C CApaApplication* NewApplication()
    {
    return new CNvgApp;
    }

GLDEF_C TInt E32Main()
    {
    return EikStart::RunApplication(NewApplication);
    }
