#include "CNewTag.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Helpers/MultimapHelper.h"
#include "../../Helpers/Helper.h"

#include <CLoading.h>
#include <CFinalSunDlg.h>
#include <CObjectDatas.h>
#include <CMapData.h>
#include <CIsoView.h>
#include "../../Ext/CFinalSunDlg/Body.h"
#include "../../Ext/CFinalSunApp/Body.h"
#include "../../Ext/CMapData/Body.h"
#include <Miscs/Miscs.h>
#include "../CObjectSearch/CObjectSearch.h"
#include "../../Ext/CTileSetBrowserFrame/TabPages/TagSort.h"
#include "../CNewScript/CNewScript.h"
#include <numeric>
#include "../CSearhReference/CSearhReference.h"
#include "../CTriggerAnnotation/CTriggerAnnotation.h"
#include "../CNewTeamTypes/CNewTeamTypes.h"
#include "../CBatchTrigger/CBatchTrigger.h"

HWND CNewTag::m_hwnd;
CFinalSunDlg* CNewTag::m_parent;
CINI& CNewTag::map = CINI::CurrentDocument;
MultimapHelper& CNewTag::rules = Variables::RulesMap;

HWND CNewTag::hSelectedTag;
HWND CNewTag::hNewTag;
HWND CNewTag::hDelTag;
HWND CNewTag::hCloTag;
HWND CNewTag::hRepeat;
HWND CNewTag::hName;
HWND CNewTag::hTrigger;
HWND CNewTag::hTurnToTrigger;
HWND CNewTag::hSearchReference;
HWND CNewTag::hDragPoint;
HWND CNewTag::hAddRelatedTrigger;
std::vector<CNewTag::TriggerRow> CNewTag::TriggerRows;
int CNewTag::SelectedTagIndex;
FString CNewTag::CurrentTagID;

// Client height of the dialog template without any extra trigger row. Measured
// once on the first layout pass, so growing and shrinking both work.
static int s_baseClientHeight = 0;

VirtualComboBoxEx CNewTag::vcbSelectedTag;
VirtualComboBoxEx CNewTag::vcbRepeat;
VirtualComboBoxEx CNewTag::vcbTrigger;

WNDPROC CNewTag::OrigDragDotProc;
WNDPROC CNewTag::OrigDragingDotProc;
bool CNewTag::m_pressed;
bool CNewTag::m_dragging;
POINT CNewTag::m_pressPtScreen;
POINT CNewTag::m_dragOffset;
HWND CNewTag::m_hDragGhost;
TargetHighlighter CNewTag::hl;
bool CNewTag::m_programmaticEdit;
bool CNewTag::m_disableRepeatSearch;
bool CNewTag::m_suppressTriggerWrite;
bool CNewTag::TriggerListChanged;
TransparencyHelper CNewTag::m_transparency;
static constexpr int DRAG_THRESHOLD = 4;
static int TempCommand = 0;
static int TempType = 0;

void CNewTag::Create(CFinalSunDlg* pWnd)
{
    m_parent = pWnd;
    m_hwnd = CreateDialog(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(340),
        pWnd->GetSafeHwnd(),
        CNewTag::DlgProc
    );

    if (m_hwnd)
        ShowWindow(m_hwnd, SW_SHOW);
    else
    {
        Logger::Error("Failed to create CNewTag.\n");
        m_parent = NULL;
        return;
    }
}

void CNewTag::Initialize(HWND& hWnd)
{
    FString buffer;
    if (Translations::GetTranslationItem("Tag.Title", buffer))
        SetWindowText(hWnd, buffer);

    auto Translate = [&hWnd, &buffer](int nIDDlgItem, const char* pLabelName)
        {
            HWND hTarget = GetDlgItem(hWnd, nIDDlgItem);
            if (Translations::GetTranslationItem(pLabelName, buffer))
                SetWindowText(hTarget, buffer);
        };
    
    Translate(1000, "Tag.Description");
    Translate(1001, "Tag.Tag");
    Translate(1003, "Tag.Add");
    Translate(1004, "Tag.Clone");
    Translate(1005, "Tag.Delete");
    Translate(1006, "Tag.Name");
    Translate(1008, "Tag.Repeat");
    Translate(1010, "Tag.Trigger");
    Translate(1012, "Tag.RepeatCases");
    Translate(1999, "SearchReferenceTitle");
    Translate(Controls::AddRelatedTrigger, "Tag.AddRelatedTrigger");
   
    hSelectedTag = GetDlgItem(hWnd, Controls::SelectedTag);
    hNewTag = GetDlgItem(hWnd, Controls::NewTag);
    hDelTag = GetDlgItem(hWnd, Controls::DelTag);
    hCloTag = GetDlgItem(hWnd, Controls::CloTag);
    hRepeat = GetDlgItem(hWnd, Controls::Repeat);
    hName = GetDlgItem(hWnd, Controls::Name);
    hTrigger = GetDlgItem(hWnd, Controls::Trigger);
    hTurnToTrigger = GetDlgItem(hWnd, Controls::TurnToTrigger);
    hSearchReference = GetDlgItem(hWnd, Controls::SearchReference);
    hDragPoint = GetDlgItem(hWnd, Controls::DragPoint);
    hAddRelatedTrigger = GetDlgItem(hWnd, Controls::AddRelatedTrigger);

    // The template already places the button at its row-0 position; make sure
    // the dialog is in a consistent state even if the template is ever edited.
    RelayoutTriggerRows(hWnd);

    if (hDragPoint)
    {
        OrigDragDotProc = (WNDPROC)SetWindowLongPtr(hDragPoint, GWLP_WNDPROC, (LONG_PTR)DragDotProc);
    }
    hl.SetBorderColor(ExtConfigs::EnableDarkMode ? RGB(0, 90, 0) : RGB(0, 180, 0));
    hl.SetBorderThickness(3);
    hl.SetBorderRadius(0);

    m_disableRepeatSearch = false;
    vcbSelectedTag.Attach(hSelectedTag, &ExtConfigs::SortByLabelName_Tag, false);
    vcbRepeat.Attach(hRepeat);
    vcbRepeat.SetAutoSearchRestriction(&m_disableRepeatSearch);
    vcbTrigger.Attach(hTrigger, &ExtConfigs::SortByLabelName_Trigger);
    vcbTrigger.SetPreFilterCallback([]() { if (TriggerListChanged) SortTriggers(); });

    Update(true);
}

void CNewTag::Update(bool updateTrigger, FString id)
{
    ShowWindow(m_hwnd, SW_SHOW);
    SetWindowPos(m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

    if (updateTrigger)
        CMapDataExt::UpdateTriggers();

    if (TagSort::Instance.IsVisible())
        TagSort::Instance.LoadAllTriggers();

    SortTags(vcbSelectedTag, SelectedTagIndex);
    vcbSelectedTag.AdjustCurSel(SelectedTagIndex);

    vcbRepeat.Clear();
    vcbRepeat.AddString((FString("0 - ") + Translations::TranslateOrDefault("TriggerRepeatType.OneTimeOr", "One Time OR")));
    vcbRepeat.AddString((FString("1 - ") + Translations::TranslateOrDefault("TriggerRepeatType.OneTimeAnd", "One Time AND")));
    vcbRepeat.AddString((FString("2 - ") + Translations::TranslateOrDefault("TriggerRepeatType.RepeatingOr", "Repeating OR")));

    SortTriggers();

    int index = -1;
    if (!id.IsEmpty())
    {
        auto text = ExtraWindow::GetTagDisplayName(id);
        index = vcbSelectedTag.FindStringExact(text);
    }

    OnSelchangeTag(false, index);
}

void CNewTag::Close(HWND& hWnd)
{
    RemoveAllTriggerRows();

    EndDialog(hWnd, NULL);

    CNewTag::m_hwnd = NULL;
    CNewTag::m_parent = NULL;
}

LRESULT CALLBACK CNewTag::DragDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_SETCURSOR:
    {
        if (CurrentTagID != "")
        {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        COLORREF clr = ExtraWindow::GetTriggerColor(CurrentTagID);

        if (clr == CLR_INVALID)
        {
            HBRUSH out = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? LTGRAY_BRUSH : DKGRAY_BRUSH);
            FillRect(hdc, &ps.rcPaint, out);
    
            RECT inner = ps.rcPaint;
            InflateRect(&inner, -2 * CFinalSunAppExt::ProgramScaleFactor, -2 * CFinalSunAppExt::ProgramScaleFactor);
    
            HBRUSH in = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? BLACK_BRUSH : WHITE_BRUSH);
            FillRect(hdc, &inner, in);
        }
        else
        {
            HBRUSH hBrush = CreateSolidBrush(clr);
            FillRect(hdc, &ps.rcPaint, hBrush);
            DeleteObject(hBrush);
        }

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    {
        if (CurrentTagID != "")
        {
            m_pressed = true;
            m_dragging = false;

            GetCursorPos(&m_pressPtScreen);

            SetCapture(hWnd);
            return 0;
        }
        break;
    }
    case WM_LBUTTONDBLCLK:
    {
        if (CIsoView::CurrentCommand->Command == 0x25)
        {
			CIsoView::CurrentCommand->Command = TempCommand;
			CIsoView::CurrentCommand->Type = TempType;
		}
        if (CurrentTagID != "")
        {
            CHOOSECOLOR cc;
            static COLORREF acrCustClr[16];
            ZeroMemory(&cc, sizeof(cc));
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hWnd;
            cc.lpCustColors = acrCustClr;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            cc.rgbResult = ExtraWindow::GetTriggerColor(CurrentTagID);
			auto old = cc.rgbResult;

			if (ChooseColor(&cc))
            {
                if (old != cc.rgbResult)
                {
                    ExtraWindow::SetTriggerColor(CurrentTagID, cc.rgbResult);                
                    InvalidateRect(hDragPoint, nullptr, TRUE);   
                    vcbSelectedTag.SetItemColors(SelectedTagIndex, cc.rgbResult);     
                    CNewTeamTypes::TagListChanged = true;    
                }
			}     
            return 0;
        }
        break;
    }
    case WM_MOUSEMOVE:
    {
        if (!m_pressed)
            break;

        POINT pt;
        GetCursorPos(&pt);

        int dx = abs(pt.x - m_pressPtScreen.x);
        int dy = abs(pt.y - m_pressPtScreen.y);

        if (!m_dragging)
        {
            if (dx >= DRAG_THRESHOLD || dy >= DRAG_THRESHOLD)
            {
                m_dragging = true;
                if (m_hDragGhost)
                {
                    DestroyWindow(m_hDragGhost);
                    m_hDragGhost = nullptr;
                }
                m_hDragGhost = CreateWindowEx(
                    WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
                    "STATIC",
                    nullptr,
                    WS_POPUP,
                    m_pressPtScreen.x - 6 * CFinalSunAppExt::ProgramScaleFactor, m_pressPtScreen.y - 6 * CFinalSunAppExt::ProgramScaleFactor,
                    12 * CFinalSunAppExt::ProgramScaleFactor, 12 * CFinalSunAppExt::ProgramScaleFactor,
                    nullptr, nullptr,
                    static_cast<HINSTANCE>(FA2sp::hInstance),
                    nullptr
                );

                if (m_hDragGhost)
                {
                    OrigDragingDotProc = (WNDPROC)SetWindowLongPtr(m_hDragGhost, GWLP_WNDPROC, (LONG_PTR)DragingDotProc);
                    SetLayeredWindowAttributes(m_hDragGhost, 0, 200, LWA_ALPHA);
                    ShowWindow(m_hDragGhost, SW_SHOW);
                }
            }
        }

        if (m_dragging)
        {
            SetWindowPos(
                m_hDragGhost,
                nullptr,
                pt.x - 6, pt.y - 6,
                0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
            );

            if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt))
            {
                TempValueHolder<int> command(CIsoView::CurrentCommand->Command, 0x25);
                TempValueHolder<int> type(CIsoView::CurrentCommand->Type, 10);
                ScreenToClient(CIsoView::GetInstance()->GetSafeHwnd(), &pt);
                CIsoView::GetInstance()->OnMouseMove(0, pt);
            }
            else
            {
                auto target = ExtraWindow::FindDropTarget(pt);
                if (target.hWnd && IsWindowEnabled(target.hWnd) 
                    && (target.type == DropType::TeamEditorTag ||
                    target.type == DropType::ActionParam0 ||
                    target.type == DropType::ActionParam1 ||
                    target.type == DropType::ActionParam2 ||
                    target.type == DropType::ActionParam3 ||
                    target.type == DropType::ActionParam4 ||
                    target.type == DropType::ActionParam5 ||
                    target.type == DropType::EventParam0 ||
                    target.type == DropType::EventParam1 ||
                    target.type == DropType::BatchTriggerListView)
                    )
                {
                    if (!hl.IsActive())
                    {
                        hl.Attach(target);
                    }
                    else if (!hl.IsSameTarget(target))
                    {
                        hl.Detach();
                        hl.Attach(target);
                    }
                }
                else if (hl.IsActive())
                {
                    hl.Detach();
                }
            }         
        }

        return 0;
    }
    case WM_CAPTURECHANGED:
    {
        if (m_dragging)
        {
            m_dragging = false;
            m_pressed = false;
            ReleaseCapture();

            SetWindowLongPtr(
                m_hDragGhost,
                GWLP_WNDPROC,
                (LONG_PTR)OrigDragingDotProc
            );
            SetWindowLongPtr(m_hDragGhost, GWLP_USERDATA, 0);

            DestroyWindow(m_hDragGhost);
            m_hDragGhost = nullptr;
            hl.Detach();
        }
        break;
    }
    case WM_LBUTTONUP:
    {
        if (!m_pressed)
            break;

        m_pressed = false;

        POINT pt;
        GetCursorPos(&pt);

        if (m_dragging)
        {
            SetWindowLongPtr(
                m_hDragGhost,
                GWLP_WNDPROC,
                (LONG_PTR)OrigDragingDotProc
            );
            SetWindowLongPtr(m_hDragGhost, GWLP_USERDATA, 0);

            DestroyWindow(m_hDragGhost);
            m_hDragGhost = nullptr;
            hl.Detach();

            if (ExtraWindow::IsPointOnIsoViewAndNotCovered(pt) && !CurrentTagID.IsEmpty())
            {
                ScreenToClient(CIsoView::GetInstance()->GetSafeHwnd(), &pt);
                if (ExtConfigs::SecondScreenSupport)
                {
                    pt.x -= GetSystemMetrics(SM_XVIRTUALSCREEN);
                    pt.y -= GetSystemMetrics(SM_YVIRTUALSCREEN);
                }
                auto coord = CIsoViewExt::GetExtension()->GetCurrentMapCoord(pt);
                int& X = coord.X; int& Y = coord.Y;
                CViewObjectsExt::ApplyTag(X, Y, CurrentTagID);
            }
            else
            {
                auto target = ExtraWindow::FindDropTarget(pt);
                if (target.hWnd)
                {
                    auto tagID = CurrentTagID + " ";
                    switch (target.type)
                    {
                    case DropType::TeamEditorTag:
                        if (CNewTeamTypes::CurrentTeamID != "")
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                CNewTeamTypes::OnDropdownTag();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                CNewTeamTypes::OnSelchangeTag();
                            }
                        }
                        break;
                    case DropType::ActionParam0:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(0);
                            }
                        }
                        break;
                    case DropType::ActionParam1:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(1);
                            }
                        }
                        break;
                    case DropType::ActionParam2:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(2);
                            }
                        }
                        break;
                    case DropType::ActionParam3:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(3);
                            }
                        }
                        break;
                    case DropType::ActionParam4:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(4);
                            }
                        }
                        break;
                    case DropType::ActionParam5:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeActionListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeActionParam(5);
                            }
                        }
                        break;
                    case DropType::EventParam0:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeEventListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeEventParam(0);
                            }
                        }
                        break;
                    case DropType::EventParam1:
                        if (target.triggerInstance && target.triggerInstance->GetHandle())
                        {
                            auto idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            if (idx == CB_ERR)
                            {
                                target.triggerInstance->OnSelchangeEventListbox();
                                idx = ExtraWindow::FindCBStringExactStart(target.hWnd, tagID);
                            }
                            if (idx != CB_ERR)
                            {
                                SendMessage(target.hWnd, CB_SETCURSEL, idx, NULL);
                                target.triggerInstance->OnSelchangeEventParam(1);
                            }
                        }
                        break;
                    case DropType::BatchTriggerListView:
                    {
                        ListViewHitResult hit;
                        if (ExtraWindow::HitTestListView(target.hWnd, pt, hit))
                        {
                            CBatchTrigger::OnDroppedIntoCell(hit.item, hit.subItem, CurrentTagID);
                        }
                    }
                    break;
                    case DropType::Unknown:
                    default:
                        break;
                    }
                }
            }  
        }
        else
        {
			TempCommand = CIsoView::CurrentCommand->Command;
			TempType = CIsoView::CurrentCommand->Type;
			CIsoView::CurrentCommand->Command = 0x25;
            CIsoView::CurrentCommand->Type = 10;
        }

        m_dragging = false;
        ReleaseCapture();
        return 0;
    }
    }

    return DefWindowProc(
        hWnd, message, wParam, lParam
    );
}

LRESULT CALLBACK CNewTag::DragingDotProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        COLORREF clr = ExtraWindow::GetTriggerColor(CurrentTagID);

        if (clr == CLR_INVALID)
        {
            HBRUSH out = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? LTGRAY_BRUSH : DKGRAY_BRUSH);
            FillRect(hdc, &ps.rcPaint, out);
    
            RECT inner = ps.rcPaint;
            InflateRect(&inner, -2 * CFinalSunAppExt::ProgramScaleFactor, -2 * CFinalSunAppExt::ProgramScaleFactor);
    
            HBRUSH in = (HBRUSH)GetStockObject(ExtConfigs::EnableDarkMode ? BLACK_BRUSH : WHITE_BRUSH);
            FillRect(hdc, &inner, in);
        }
        else
        {
            HBRUSH hBrush = CreateSolidBrush(clr);
            FillRect(hdc, &ps.rcPaint, hBrush);
            DeleteObject(hBrush);
        }

        EndPaint(hWnd, &ps);
        return 0;
    }
    }

    return DefWindowProc(
        hWnd, message, wParam, lParam
    );
}

BOOL CALLBACK CNewTag::DlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_ACTIVATE:
    {
        if (SelectedTagIndex >= 0 && SelectedTagIndex <vcbSelectedTag.GetCount())
        {
            if (CTriggerAnnotation::GetHandle())
            {
                CTriggerAnnotation::Type = AnnoTag;
                CTriggerAnnotation::ID = CurrentTagID;
                ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
            }

            if (CSearhReference::bFollowActiveWindow && CSearhReference::GetHandle())
            { 
                CSearhReference::SetSearchType(4);
                CSearhReference::SetSearchID(CurrentTagID);
                ::SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
            }
        }
        return TRUE;
    }
    case WM_INITDIALOG:
    {
        CNewTag::Initialize(hWnd);
        m_transparency.Init(hWnd, "TagEditorOpacity");
        return TRUE;
    }
    case WM_COMMAND:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TagEditorOpacity"))
            return TRUE;
        WORD ID = LOWORD(wParam);
        WORD CODE = HIWORD(wParam);
        switch (ID)
        {
        case Controls::NewTag:
            if (CODE == BN_CLICKED)
                OnClickNewTag();
            break;
        case Controls::DelTag:
            if (CODE == BN_CLICKED)
                OnClickDelTag(hWnd);
            break;
        case Controls::CloTag:
            if (CODE == BN_CLICKED)
                OnClickCloTag(hWnd);
            break;
        case Controls::SearchReference:
            if (CODE == BN_CLICKED)
                OnClickSearchReference(hWnd);
            break;
        case Controls::TurnToTrigger:
            if (CODE == BN_CLICKED)
                OnClickTurnToTrigger(hWnd);
            break;
        case Controls::AddRelatedTrigger:
            if (CODE == BN_CLICKED)
                OnClickAddRelatedTrigger(hWnd);
            break;
        case Controls::SelectedTag:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTag();
            break;
        case Controls::Trigger:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeTrigger();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeTrigger(true);
            else if (CODE == CBN_DROPDOWN && TriggerListChanged && !vcbTrigger.IsProgrammaticDropdown())
                OnDropdownTrigger();
            break;
        case Controls::Repeat:
            if (CODE == CBN_SELCHANGE)
                OnSelchangeRepeat();
            else if (CODE == CBN_EDITCHANGE)
                OnSelchangeRepeat(true);
            break;
        case Controls::Name:
            if (CODE == EN_CHANGE && !m_programmaticEdit)
                OnEditchangeName();
            break;
        default:
        {
            // Dynamically created "extra trigger" combos (see AddTriggerRow).
            const int ctrlId = static_cast<int>(ID);
            if (ctrlId >= ExtraTriggerIDBase && ctrlId < ExtraTriggerIDBase + MaxExtraTriggerRows)
            {
                const int rowIndex = ctrlId - ExtraTriggerIDBase;
                if (CODE == CBN_SELCHANGE)
                    OnExtraTriggerChanged(rowIndex, false);
                else if (CODE == CBN_EDITCHANGE)
                    OnExtraTriggerChanged(rowIndex, true);
                else if (CODE == CBN_DROPDOWN)
                    OnDropdownExtraTrigger(rowIndex);
            }
            break;
        }
        }
        break;
    }
    case WM_CLOSE:
    {
        CNewTag::Close(hWnd);
        return TRUE;
    }
    case 114514: // used for update
    {
        Update(true);
        return TRUE;
    }
    case 114515: // used for Trigger update
    {
        Update(false, CurrentTagID);
        return TRUE;
    }
    case WM_MEASUREITEM:
    {
        VirtualComboBoxEx::SetWindowHeight(hWnd, lParam);
        return TRUE;
    }
    default:
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "TagEditorOpacity"))
            return TRUE;
        break;
    }

    // Process this message through default handler
    return FALSE;
}

void CNewTag::SortTags(VirtualComboBoxEx& vcb, int& selectedIndex, FString id, bool clear)
{
    if (clear)
        vcb.Clear();
    std::vector<std::pair<FString, FString>> labels;
    if (auto pSection = map.GetSection("Tags")) {
        for (auto& pair : pSection->GetEntities()) {
            labels.push_back(std::make_pair(pair.first, ExtraWindow::GetTagDisplayName(pair.first)));
        }
    }

    bool tmp = ExtConfigs::SortByLabelName;
    ExtConfigs::SortByLabelName = ExtConfigs::SortByLabelName_Tag;
    ExtraWindow::SortLabels(labels, false);
    ExtConfigs::SortByLabelName = tmp;

    for (auto& [id, name] : labels)
    {
		vcb.AddString(name, ExtraWindow::GetTriggerColor(id));		
    }
    if (id != "") {
        selectedIndex = vcb.FindStringExact(ExtraWindow::GetTagDisplayName(id));
        vcb.SetCurSel(selectedIndex);
    }
}

void CNewTag::PopulateTriggerCombo(VirtualComboBoxEx& vcb)
{
    std::vector<std::pair<FString, FString>> labels;
    for (auto& triggerPair : CMapDataExt::Triggers) {
        auto& trigger = triggerPair.second;
        labels.push_back(std::make_pair(trigger->ID, ExtraWindow::GetTriggerDisplayName(trigger->ID)));
    }

    bool tmp = ExtConfigs::SortByLabelName;
    ExtConfigs::SortByLabelName = ExtConfigs::SortByLabelName_Trigger;
    ExtraWindow::SortLabels(labels, false);
    ExtConfigs::SortByLabelName = tmp;

    vcb.Clear();
    for (auto& [id, name] : labels)
    {
		vcb.AddString(name, ExtraWindow::GetTriggerColor(id));		
    }
}

void CNewTag::SortTriggers()
{
    PopulateTriggerCombo(vcbTrigger);
    TriggerListChanged = false;
}

void CNewTag::OnDropdownTrigger()
{
    int curSel = vcbTrigger.GetCurSel();
    FString text = vcbTrigger.GetEditText();
    FString::TrimIndex(text);
    text += " ";

    SortTriggers();

    int idx = vcbTrigger.FindStringExactStart(text);
    if (idx != CB_ERR)
    {
        vcbTrigger.SetCurSel(idx);
    }
    else
    {
        FString::TrimIndex(text);
        vcbTrigger.SetEditText(text);
    }
}

void CNewTag::OnSelchangeTrigger(bool edited)
{
    // The trigger field may now hold several triggers (comma separated).
    // Rebuild the whole list from every combo instead of patching param #2.
    if (SelectedTagIndex < 0 || m_suppressTriggerWrite)
        return;

    (void)edited;
    RebuildTagTriggers();
}

void CNewTag::OnSelchangeRepeat(bool edited)
{
    if (SelectedTagIndex < 0)
        return;

    FString text = vcbRepeat.GetSelectedText(edited);
    if (text.empty())
        return;

    FString::TrimIndex(text);
    text.Replace(",", "");

    FString value = map.GetString("Tags", CurrentTagID);
    value.SetParam(0, text);

    map.WriteString("Tags", CurrentTagID, value);
}

void CNewTag::OnEditchangeName()
{
    if (SelectedTagIndex < 0)
        return;

    CNewTeamTypes::TagListChanged = true;
    char buffer[512]{ 0 };
    GetWindowText(hName, buffer, 511);
    FString text = buffer;
    text.Replace(",", "");
    FString value = map.GetString("Tags", CurrentTagID);
    value.SetParam(1, text);
    map.WriteString("Tags", CurrentTagID, value);

    FString name = ExtraWindow::FormatTriggerDisplayName(CurrentTagID, text);
    vcbSelectedTag.ReplaceString(SelectedTagIndex, name, ExtraWindow::GetTriggerColor(CurrentTagID));
    vcbSelectedTag.SetCurSel(SelectedTagIndex);
}

void CNewTag::OnSelchangeTag(bool edited, int specificIdx)
{
    auto clear = []()
    {
        m_programmaticEdit = true;
        vcbSelectedTag.SetCurSel(-1);
        vcbRepeat.SetCurSel(-1);
        vcbTrigger.SetCurSel(-1);
        SendMessage(hName, WM_SETTEXT, 0, (LPARAM)"");
        m_programmaticEdit = false;
    };
    if (specificIdx != -1)
    {
        SelectedTagIndex = specificIdx;
        vcbSelectedTag.SetCurSel(SelectedTagIndex);
    }
    else
    {
        SelectedTagIndex = vcbSelectedTag.GetCurSel();
    }
    if (SelectedTagIndex < 0 || SelectedTagIndex >= vcbSelectedTag.GetCount())
    {
        clear();
        CurrentTagID = "";
        InvalidateRect(hDragPoint, nullptr, TRUE);
    }

    if (TriggerListChanged)
        SortTriggers();

    FString pID = vcbSelectedTag.GetItemText(SelectedTagIndex);
    FString::TrimIndex(pID);

    CurrentTagID = pID;
    InvalidateRect(hDragPoint, nullptr, TRUE);

    if (CTriggerAnnotation::GetHandle())
    {
        CTriggerAnnotation::Type = AnnoTag;
        CTriggerAnnotation::ID = CurrentTagID;
        ::SendMessage(CTriggerAnnotation::GetHandle(), 114515, 0, 0);
    }

    if (CSearhReference::bFollowActiveWindow && CSearhReference::GetHandle())
    { 
        CSearhReference::SetSearchType(4);
        CSearhReference::SetSearchID(CurrentTagID);
        ::SendMessage(CSearhReference::GetHandle(), 114515, 0, 0);
    }

    if (auto pTag = map.TryGetString("Tags", CurrentTagID))
    {
        auto values = FString::SplitString(*pTag, 2);
        values[0].Trim();
        values[1].Trim();
        values[2].Trim();
        auto repeat = atoi(values[0]);
        auto& name = values[1];
        auto& trigger = values[2];

        // Param #2 and everything after it are this tag's triggers. A tag is
        // normally written as "repeat,name,trigger", but a multi-trigger tag is
        // "repeat,name,trigger1,trigger2,..." so collect them all.
        std::vector<FString> allTriggers;
        for (size_t i = 2; i < values.size(); ++i)
        {
            FString one = values[i];
            one.Trim();
            allTriggers.push_back(one);
        }

        m_programmaticEdit = true;
        m_suppressTriggerWrite = true;

        SendMessage(hName, WM_SETTEXT, 0, name);
        if (repeat >= 0 && repeat <= 2)
            vcbRepeat.SetCurSel(repeat);
        else
            vcbRepeat.SetEditText(values[0]);

        auto displayName = ExtraWindow::GetTriggerDisplayName(trigger);
        int idx = vcbTrigger.FindStringExact(displayName);
        if (idx != CB_ERR)
            vcbTrigger.SetCurSel(idx);
        else
            vcbTrigger.SetEditText(trigger);

        SyncTriggerRows(allTriggers);

        m_suppressTriggerWrite = false;
        m_programmaticEdit = false;
    }
    else
    {
        clear();
        m_suppressTriggerWrite = true;
        SyncTriggerRows(std::vector<FString>());
        m_suppressTriggerWrite = false;
    }
}

void CNewTag::OnClickNewTag()
{
    auto pTrigger = map.GetSection("Triggers");
    if (!pTrigger || pTrigger->GetEntities().empty())
    {
        ::MessageBox(GetHandle(), 
            Translations::TranslateOrDefault("Tag.NewTagFailed",
            "Before creating tags, you need at least one trigger."), 
            Translations::TranslateOrDefault("Error", "Error"),
            MB_ICONWARNING);
        return;
    }

    CNewTeamTypes::TagListChanged = true;

    FString key = CMapDataExt::GetAvailableIndex(EIndexType::Tag);
    FString value;

    FString name = "";
    if (TagSort::CreateFromTagSort)
        name = TagSort::Instance.GetCurrentPrefix();
    name += "New Tag";
    value.Format("0,%s,%s", name, *pTrigger->GetKeyAt(0));

    map.WriteString("Tags", key, value);

    SortTags(vcbSelectedTag, SelectedTagIndex, key);
    OnSelchangeTag();

    if (TagSort::Instance.IsVisible())
        TagSort::Instance.LoadAllTriggers();
}

void CNewTag::OnClickDelTag(HWND& hWnd)
{
    if (SelectedTagIndex < 0)
        return;
    int result = MessageBox(hWnd,
        Translations::TranslateOrDefault("Tag.DelWarn", "Are you sure to delete the selected tag? This may cause the attached trigger to don't work anymore, if no other tag has the trigger attached."),
        Translations::TranslateOrDefault("Tag.DelTitle", "Delete tag"), MB_YESNO | MB_ICONQUESTION);

    if (result == IDNO)
        return;

    CNewTeamTypes::TagListChanged = true;
    map.DeleteKey("Tags", CurrentTagID);

    int idx = SelectedTagIndex;
    vcbSelectedTag.DeleteString(idx);
    if (vcbSelectedTag.GetCount())
        idx--;
    if (idx < 0)
        idx = 0;
    vcbSelectedTag.SetCurSel(idx);
    OnSelchangeTag();
    if (TagSort::Instance.IsVisible())
        TagSort::Instance.LoadAllTriggers();
}

void CNewTag::OnClickCloTag(HWND& hWnd)
{
    if (SelectedTagIndex < 0)
        return;

    auto key = CMapDataExt::GetAvailableIndex(EIndexType::Tag);
    FString value = map.GetString("Tags", CurrentTagID);
    auto oldName = FString::GetParam(value, 1);
    FString newName = ExtraWindow::GetCloneName(oldName);
    value.SetParam(1, newName);

    CINI::CurrentDocument->WriteString("Tags", key, value);
    ExtraWindow::SetTriggerColor(key, ExtraWindow::GetTriggerColor(CurrentTagID));
    
    SortTags(vcbSelectedTag, SelectedTagIndex, key);
    OnSelchangeTag();
    if (TagSort::Instance.IsVisible())
        TagSort::Instance.LoadAllTriggers();
}

void CNewTag::OnClickTurnToTrigger(HWND& hWnd)
{
    if (SelectedTagIndex < 0)
        return;

    FString text = vcbTrigger.GetEditText();
    if (text.empty())
        return;

    FString::TrimIndex(text);

    auto& editor = CNewTrigger::GetFirstValidInstance();
    if (editor.GetHandle() == NULL)
        editor.Create(m_parent);
    for (const auto& [ID, trigger] : CMapDataExt::Triggers)
    {
        if (trigger->Tag == text)
        {
            text = trigger->ID;
            break;
        }
    }

    auto dlg = GetDlgItem(editor.GetHandle(), CNewTrigger::Controls::SelectedTrigger);
    auto idx = SendMessage(dlg, CB_FINDSTRINGEXACT, 0, ExtraWindow::GetTriggerDisplayName(text));
    if (idx == CB_ERR)
        return;
    SendMessage(dlg, CB_SETCURSEL, idx, NULL);
    editor.OnSelchangeTrigger();
    SetWindowPos(editor.GetHandle(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CNewTag::OnClickSearchReference(HWND& hWnd)
{
    if (SelectedTagIndex < 0)
        return;

    CSearhReference::SetSearchType(4);
    CSearhReference::SetSearchID(CurrentTagID);
    if (CSearhReference::GetHandle() == NULL)
    { 
        CSearhReference::Create(m_parent);
    }
    else
    {
        ::SendMessage(CSearhReference::GetHandle(), 114514, 0, 0);
    }
}

// ===========================================================================
// Multi-trigger support
// ---------------------------------------------------------------------------
// A tag used to hold exactly one trigger because the map format wrote only
// "repeat,name,trigger". The engine side (FallingStars [MultiTrigger]) accepts
// "repeat,name,trigger1,trigger2,...", so the editor has to be able to author
// that. Instead of changing the dialog template for a fixed number of rows, we
// create label+combo pairs at runtime and push everything below them down.
// ===========================================================================

void CNewTag::PlaceInDialogUnits(HWND hWnd, HWND hChild, int x, int y, int w, int h)
{
    if (!hWnd || !hChild)
        return;

    RECT rc{ x, y, x + w, y + h };
    if (!MapDialogRect(hWnd, &rc))
        return;

    SetWindowPos(hChild, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

void CNewTag::AddTriggerRow(HWND hWnd, int rowIndex)
{
    if (!hWnd || rowIndex < 0 || rowIndex >= MaxExtraTriggerRows)
        return;

    const int idCombo = ExtraTriggerIDBase + rowIndex;
    const int idLabel = ExtraTriggerLabelBase + rowIndex;

    HWND hLabel = CreateWindowExA(0, "STATIC", "Trigger:",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10,
        hWnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(idLabel)),
        nullptr, nullptr);

    // Same style as the template combo (id 1011) so VirtualComboBoxEx, owner
    // draw, sorting and colours all behave identically.
    HWND hCombo = CreateWindowExA(0, "COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP |
        CBS_DROPDOWN | CBS_OWNERDRAWFIXED | CBS_AUTOHSCROLL,
        0, 0, 10, 100,
        hWnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(idCombo)),
        nullptr, nullptr);

    if (!hLabel || !hCombo)
    {
        if (hLabel)
            DestroyWindow(hLabel);
        if (hCombo)
            DestroyWindow(hCombo);
        return;
    }

    HFONT hFont = reinterpret_cast<HFONT>(SendMessage(hWnd, WM_GETFONT, 0, 0));
    if (hFont)
    {
        SendMessage(hLabel, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
        SendMessage(hCombo, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), TRUE);
    }

    TriggerRow row;
    row.hLabel = hLabel;
    row.hCombo = hCombo;
    row.vcb = std::make_unique<VirtualComboBoxEx>();
    row.vcb->Attach(hCombo, &ExtConfigs::SortByLabelName_Trigger);
    PopulateTriggerCombo(*row.vcb);

    TriggerRows.push_back(std::move(row));
    UpdateTriggerRowLabel(rowIndex);
}

void CNewTag::RemoveAllTriggerRows()
{
    // Detach first: VirtualComboBoxEx subclasses the combo/edit/list windows,
    // so it has to give them back before they are destroyed.
    for (auto& row : TriggerRows)
    {
        if (row.vcb)
            row.vcb->Detach();
    }
    for (auto& row : TriggerRows)
    {
        if (row.hCombo)
            DestroyWindow(row.hCombo);
        if (row.hLabel)
            DestroyWindow(row.hLabel);
    }
    TriggerRows.clear();
}

void CNewTag::UpdateTriggerRowLabel(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= static_cast<int>(TriggerRows.size()))
        return;

    // Reuse the translated "Trigger:" caption, but without its colon, so the
    // rows read "Trigger 2:", "Trigger 3:", ...
    FString base = Translations::TranslateOrDefault("Tag.Trigger", "Trigger:");
    base.Trim();
    while (!base.empty() && (base.back() == ':' || base.back() == ' '))
        base.pop_back();

    FString label;
    label.Format("%s %d:", base.c_str(), rowIndex + 2);
    SetWindowText(TriggerRows[rowIndex].hLabel, label);
}

void CNewTag::RelayoutTriggerRows(HWND hWnd)
{
    if (!hWnd)
        return;

    static constexpr int kRowPitch = 20;    // one row of controls, in dialog units
    static constexpr int kFirstRowY = 116;  // "Trigger:" row from the template

    const int n = static_cast<int>(TriggerRows.size());

    for (int i = 0; i < n; ++i)
    {
        const int y = kFirstRowY + kRowPitch * (i + 1);
        PlaceInDialogUnits(hWnd, TriggerRows[i].hLabel, 7, y + 1, 48, 13);
        PlaceInDialogUnits(hWnd, TriggerRows[i].hCombo, 61, y, 212, 135);
    }

    // Everything from the button downwards moves by one row per added block.
    const int buttonY = kFirstRowY + kRowPitch * (n + 1);
    PlaceInDialogUnits(hWnd, hAddRelatedTrigger, 61, buttonY, 120, 14);
    PlaceInDialogUnits(hWnd, GetDlgItem(hWnd, Controls::RepeatCases), 7, buttonY + kRowPitch, 290, 63);

    // Grow or shrink the dialog so that the moved block is still fully visible.
    // The delta is measured in dialog units and converted to pixels, then the
    // window keeps its current position.
    int extraPixels = 0;
    {
        RECT pitch{ 0, 0, 0, kRowPitch * n };
        if (!MapDialogRect(hWnd, &pitch))
            return;
        extraPixels = pitch.bottom;
    }

    RECT client{};
    GetClientRect(hWnd, &client);

    if (s_baseClientHeight <= 0)
        s_baseClientHeight = client.bottom;   // first call: no extra rows yet

    if (s_baseClientHeight <= 0)
        return;

    const int target = s_baseClientHeight + extraPixels;
    const int dh = target - client.bottom;
    if (dh == 0)
        return;

    RECT wr{};
    GetWindowRect(hWnd, &wr);
    SetWindowPos(hWnd, nullptr, 0, 0,
        wr.right - wr.left, wr.bottom - wr.top + dh,
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(hWnd, nullptr, TRUE);
}

void CNewTag::SyncTriggerRows(const std::vector<FString>& triggers)
{
    if (!m_hwnd)
        return;

    // triggers[0] is already shown in the main combo (id 1011); the rest need
    // one extra row each.
    int need = static_cast<int>(triggers.size()) - 1;
    if (need < 0)
        need = 0;
    if (need > MaxExtraTriggerRows)
        need = MaxExtraTriggerRows;

    // Switching to a tag with fewer triggers drops the surplus rows, so the
    // dialog and the visible rows always match the selected tag.
    while (static_cast<int>(TriggerRows.size()) > need)
    {
        auto& row = TriggerRows.back();
        if (row.vcb)
            row.vcb->Detach();
        if (row.hCombo)
            DestroyWindow(row.hCombo);
        if (row.hLabel)
            DestroyWindow(row.hLabel);
        TriggerRows.pop_back();
    }

    while (static_cast<int>(TriggerRows.size()) < need)
        AddTriggerRow(m_hwnd, static_cast<int>(TriggerRows.size()));

    for (int i = 0; i < static_cast<int>(TriggerRows.size()); ++i)
    {
        auto& row = TriggerRows[i];
        if (!row.vcb)
            continue;

        FString value = (i + 1 < static_cast<int>(triggers.size())) ? triggers[i + 1] : FString();
        value.Trim();

        if (value.empty())
        {
            row.vcb->SetCurSel(-1);
            row.vcb->SetEditText("");
        }
        else
        {
            const int idx = row.vcb->FindStringExact(ExtraWindow::GetTriggerDisplayName(value));
            if (idx != CB_ERR)
                row.vcb->SetCurSel(idx);
            else
                row.vcb->SetEditText(value);
        }
    }

    RelayoutTriggerRows(m_hwnd);
}

void CNewTag::RebuildTagTriggers()
{
    if (m_suppressTriggerWrite)
        return;
    if (SelectedTagIndex < 0 || CurrentTagID.empty())
        return;

    FString value = map.GetString("Tags", CurrentTagID);
    if (value.empty())
        return;

    std::vector<FString> parts = FString::SplitString(value, 2);
    FString repeat = parts[0];
    FString name = parts[1];

    std::vector<FString> triggers;
    auto collect = [&triggers](const char* raw)
    {
        if (!raw || !raw[0])
            return;
        FString one = raw;
        FString::TrimIndex(one);   // "0A000001 Some Name" -> "0A000001"
        one.Replace(",", "");      // never break the comma separated format
        one.Trim();
        if (!one.empty())
            triggers.push_back(one);
    };

    collect(vcbTrigger.GetEditText());
    for (auto& row : TriggerRows)
    {
        if (row.vcb)
            collect(row.vcb->GetEditText());
    }

    FString joined = FString::Join(triggers, ",");
    FString rebuilt;
    rebuilt.Format("%s,%s,%s", repeat.c_str(), name.c_str(), joined.c_str());

    map.WriteString("Tags", CurrentTagID, rebuilt);
}

void CNewTag::OnClickAddRelatedTrigger(HWND& hWnd)
{
    if (SelectedTagIndex < 0 || CurrentTagID.empty())
        return;
    if (static_cast<int>(TriggerRows.size()) >= MaxExtraTriggerRows)
        return;

    AddTriggerRow(hWnd, static_cast<int>(TriggerRows.size()));
    RelayoutTriggerRows(hWnd);

    if (!TriggerRows.empty() && TriggerRows.back().hCombo)
        SetFocus(TriggerRows.back().hCombo);
}

void CNewTag::OnExtraTriggerChanged(int rowIndex, bool edited)
{
    (void)edited;
    if (m_suppressTriggerWrite)
        return;
    if (rowIndex < 0 || rowIndex >= static_cast<int>(TriggerRows.size()))
        return;

    RebuildTagTriggers();
}

void CNewTag::OnDropdownExtraTrigger(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= static_cast<int>(TriggerRows.size()))
        return;

    auto& row = TriggerRows[rowIndex];
    if (!row.vcb || !TriggerListChanged)
        return;

    // A trigger was added/renamed elsewhere: rebuild this row's list but keep
    // whatever the user already typed.
    FString current = row.vcb->GetEditText();
    PopulateTriggerCombo(*row.vcb);

    const int idx = row.vcb->FindStringExact(current);
    if (idx != CB_ERR)
        row.vcb->SetCurSel(idx);
    else
        row.vcb->SetEditText(current);
}
