#pragma once

// MFC comes first: this legacy project links MFC42 and afxv_w32.h rejects a
// translation unit that already pulled in <windows.h>.
#include <FA2PP.h>

class Trigger;

// Visual editor for the FallingStars per-trigger event logic.
//
// One row per event, and a toggle button between every two neighbouring rows
// that switches that joint between "and" and "or" (default "and"). The result
// is written back to Trigger::EventLogic as a flat chain such as
// "1 and 2 or 3"; when every joint is "and" the string is cleared so the map
// keeps the engine default instead of storing a redundant expression.
class CTriggerLogicDlg
{
public:
    // Shows the dialog modally. Returns true when the user pressed OK, in
    // which case trigger->EventLogic has been updated but not saved yet.
    static bool Show(HWND hParent, Trigger* trigger);
};
