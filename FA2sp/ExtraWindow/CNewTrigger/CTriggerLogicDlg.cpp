#include "CTriggerLogicDlg.h"
#include "CNewTrigger.h"
#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../Common.h"

#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

// NOTE: this project is compiled with /source-charset:gbk. Every literal in
// this file must stay ASCII, otherwise the GBK decoder eats the following
// lines. UI text lives in CNewTrigger.rc, this file only builds controls.

namespace
{
constexpr int IDD_TRIGGER_LOGIC = 350;   // 350 is free; 301-349 are taken
constexpr int IDC_LOGIC_HINT = 3000;
constexpr int IDC_LOGIC_VIEW = 3001;
constexpr int IDC_LOGIC_SCROLL = 3002;
constexpr int IDC_LOGIC_EXPR = 3003;
constexpr int IDC_LOGIC_HELP = 3004;
constexpr int IDC_LOGIC_RESET = 3006;

constexpr int IDC_ROW_BUTTON_BASE = 4100;

// Row metrics in pixels. A row is one condition, the gap below it holds the
// joint button that binds it to the next row.
constexpr int ROW_H = 16;
constexpr int GAP_H = 15;
constexpr int UNIT_H = ROW_H + GAP_H;
constexpr int PAD = 4;
constexpr int TEXT_LEFT = PAD + 20;

// ---------------------------------------------------------------------------
// Localised UI text
//
// The dialog takes its language from FinalAlert.ini [FinalSun] LanguageSP, the
// same value the Options dialog writes and the rest of the editor reads, so
// switching FA2 between English and Chinese switches this dialog with it - no
// restart and no second ini file. This source stays pure ASCII (the project is
// compiled with /source-charset:gbk), so every Chinese string below is spelled
// with \u escapes and converted to the ANSI code page at runtime by
// ExtraWindow::TrAnsi.
// ---------------------------------------------------------------------------
const char kEnHelp[] =
    "Event logic (FallingStars extension)\r\n"
    "\r\n"
    "Each row is one event of this trigger, in event list order.\r\n"
    "The button between two rows decides how they combine:\r\n"
    "    and   both sides have to hold\r\n"
    "    or    either side is enough\r\n"
    "\r\n"
    "The chain is read from top to bottom. 'and' binds tighter than\r\n"
    "'or', exactly like the expression stored in the map, so\r\n"
    "    1 and 2 or 3     means (1 AND 2) OR 3\r\n"
    "\r\n"
    "When every button reads 'and' the expression is removed from the\r\n"
    "map and the engine default applies (all events must hold).\r\n"
    "\r\n"
    "Parentheses and NOT are not editable here. If the saved expression\r\n"
    "already uses them, this dialog shows a plain AND chain and asks\r\n"
    "before replacing it.\r\n"
    "\r\n"
    "The symbolic form works in the map as well: & means and, | means or,\r\n"
    "! means NOT, and & / | nest exactly like and / or.";


const wchar_t kZhHelp[] =
    L"\u4E8B\u4EF6\u903B\u8F91\uFF08FallingStars \u6269\u5C55\uFF09\r\n\r\n\u6BCF"
    L"\u4E00\u884C\u4EE3\u8868\u672C\u89E6\u53D1\u5668\u7684\u4E00\u4E2A\u4E8B"
    L"\u4EF6\uFF0C\u987A\u5E8F\u4E0E\u4E0A\u65B9\u4E8B\u4EF6\u5217\u8868\u4E00"
    L"\u81F4\u3002\r\n\u4E24\u884C\u4E4B\u95F4\u7684\u6309\u94AE\u51B3\u5B9A\u5B83"
    L"\u4EEC\u5982\u4F55\u7EC4\u5408\uFF1A\r\n    \u4E0E   \u4E24\u8FB9\u90FD"
    L"\u5FC5\u987B\u6210\u7ACB\r\n    \u6216   \u4EFB\u610F\u4E00\u8FB9\u6210"
    L"\u7ACB\u5373\u53EF\r\n\u6309\u94AE\u663E\u793A\u4E2D\u6587\uFF0C\u5B58\u6863"
    L"\u91CC\u5199\u7684\u662F and / or\u3002\r\n\r\n\u94FE\u8DEF\u81EA\u4E0A"
    L"\u800C\u4E0B\u8BFB\u53D6\uFF0C\u300C\u4E0E\u300D\u4F18\u5148\u4E8E\u300C"
    L"\u6216\u300D\uFF0C\u4E0E\u5730\u56FE\u4E2D\u4FDD\u5B58\u7684\r\n\u8868\u8FBE"
    L"\u5F0F\u5B8C\u5168\u4E00\u81F4\uFF0C\u56E0\u6B64\r\n    1 \u4E0E 2 \u6216 3 "
    L"    \u7B49\u4EF7\u4E8E (1 AND 2) OR 3\r\n\r\n\u5F53\u6240\u6709\u6309\u94AE"
    L"\u90FD\u662F\u300C\u4E0E\u300D\u65F6\uFF0C\u8868\u8FBE\u5F0F\u4F1A\u4ECE"
    L"\u5730\u56FE\u91CC\u79FB\u9664\uFF0C\u6539\u7531\u5F15\u64CE\r\n\u9ED8\u8BA4"
    L"\u89C4\u5219\u751F\u6548\uFF08\u6240\u6709\u4E8B\u4EF6\u90FD\u5FC5\u987B"
    L"\u6EE1\u8DB3\uFF09\u3002\r\n\r\n\u62EC\u53F7\u4E0E NOT \u4E0D\u80FD\u5728"
    L"\u8FD9\u91CC\u7F16\u8F91\u3002\u5982\u679C\u5B58\u6863\u91CC\u7684\u8868"
    L"\u8FBE\u5F0F\u5DF2\u7ECF\u7528\u5230\r\n\u5B83\u4EEC\uFF0C\u672C\u5BF9\u8BDD"
    L"\u6846\u4F1A\u6309\u7EAF\u300C\u4E0E\u300D\u94FE\u663E\u793A\uFF0C\u5E76"
    L"\u5728\u66FF\u6362\u524D\u8BE2\u95EE\u3002\r\n\r\n\u7B26\u53F7\u5199\u6CD5"
    L"\u540C\u6837\u6709\u6548\uFF1A& \u8868\u793A\u4E0E\uFF0C| \u8868\u793A\u6216"
    L"\uFF0C! \u8868\u793A NOT\u3002\r\n\u4F8B\u5982 1 & (2 | 3) \u4E0E\u300C1 "
    L"\u4E0E\uFF082 \u6216 3\uFF09\u300D\u7B49\u4EF7\u3002";

const wchar_t kZhTitle[] =
    L"\u4E8B\u4EF6\u903B\u8F91";

const wchar_t kZhHint[] =
    L"\u70B9\u51FB\u4E24\u884C\u4E4B\u95F4\u7684\u6309\u94AE\u5207\u6362\u300C"
    L"\u4E0E / \u6216\u300D";

const wchar_t kZhExprLabel[] =
    L"\u8868\u8FBE\u5F0F\uFF1A";

const wchar_t kZhAllAnd[] =
    L"\u5168\u90E8\u4E3A\u300C\u4E0E\u300D";

const wchar_t kZhAnd[] =
    L"\u4E0E";

const wchar_t kZhOr[] =
    L"\u6216";

const wchar_t kZhDefaultNote[] =
    L"    \uFF08\u9ED8\u8BA4\uFF1A\u5168\u90E8\u6EE1\u8DB3\uFF09";

const wchar_t kZhAdvanced[] =
    L"\u5B58\u6863\u8868\u8FBE\u5F0F\u542B\u62EC\u53F7\u6216 NOT\uFF0C\u5DF2\u6309"
    L"\u7EAF\u300C\u4E0E\u300D\u94FE\u663E\u793A\uFF0C\u786E\u5B9A\u540E\u4F1A"
    L"\u88AB\u66FF\u6362\u3002";

const wchar_t kZhNoEvents[] =
    L"\u8FD9\u4E2A\u89E6\u53D1\u5668\u8FD8\u6CA1\u6709\u4E8B\u4EF6\u3002\u8BF7"
    L"\u5148\u6DFB\u52A0\u4E8B\u4EF6\uFF0C\u518D\u63CF\u8FF0\u5B83\u4EEC\u5982"
    L"\u4F55\u7EC4\u5408\u3002";

const wchar_t kZhConfirm[] =
    L"\u8FD9\u4E2A\u5730\u56FE\u4FDD\u5B58\u7684\u8868\u8FBE\u5F0F\u4E0D\u662F"
    L"\u7EAF\u300C\u4E0E / \u6216\u300D\u94FE\uFF08\u542B\u62EC\u53F7\u6216 NOT"
    L"\uFF09\u3002\r\n\r\n\u7EE7\u7EED\u5E76\u7528\u5217\u8868\u4E2D\u7684\u94FE"
    L"\u66FF\u6362\u5B83\u5417\uFF1F";

const wchar_t kZhOK[] =
    L"\u786E\u5B9A";

const wchar_t kZhCancel[] =
    L"\u53D6\u6D88";

// English on an English editor, Chinese on a Chinese one. Both branches come
// from the tables above, so a missing language pack can only fall back to
// English, never to a half translated dialog.
std::string T(const char* en, const wchar_t* zh)
{
    return ExtraWindow::TrAnsi(en, zh);
}

struct LogicCtx
{
    Trigger* Trig = nullptr;
    std::vector<bool> Gaps;   // Gaps[i] joins condition i and i+1; true = or
    std::vector<HWND> RowIndex;
    std::vector<HWND> RowText;
    std::vector<HWND> GapButtons;

    HWND View = nullptr;
    HWND Scroll = nullptr;
    HWND Expr = nullptr;
    HWND Hint = nullptr;

    int ScrollPos = 0;
    int ViewH = 0;
    int ContentH = 0;
    bool Advanced = false;    // stored expression is not a flat chain
};

WNDPROC ViewProcOld = nullptr;

std::string Trim(const std::string& s)
{
    size_t b = 0;
    size_t e = s.size();
    while (b < e && (unsigned char)s[b] <= ' ') ++b;
    while (e > b && (unsigned char)s[e - 1] <= ' ') --e;
    return s.substr(b, e - b);
}

std::string IntToStr(int v)
{
    char buf[16]{ 0 };
    sprintf_s(buf, "%d", v);
    return std::string(buf);
}

// Parses a flat chain ("1 and 2 or 3") into the operator of every joint.
// Returns false for anything richer than a flat chain (parentheses, NOT,
// indices out of order, trailing operator) so the caller can warn instead of
// silently rewriting an expression the dialog cannot represent.
bool ParseFlat(const std::string& expr, int count, std::vector<bool>& gapsOut)
{
    const int gapCount = count > 0 ? count - 1 : 0;
    gapsOut.assign(gapCount, false);

    const std::string s = Trim(expr);
    if (s.empty())
        return true;
    if (gapCount == 0)
        return false;

    std::vector<bool> ops;
    size_t i = 0;
    int wantIndex = 1;
    bool wantOperand = true;

    while (true)
    {
        while (i < s.size() && (unsigned char)s[i] <= ' ') ++i;
        if (i >= s.size())
            break;

        if (wantOperand)
        {
            if (!isdigit((unsigned char)s[i]))
                return false;

            const size_t start = i;
            while (i < s.size() && isdigit((unsigned char)s[i])) ++i;
            const int idx = atoi(s.substr(start, i - start).c_str());
            if (idx != wantIndex)
                return false;

            ++wantIndex;
            wantOperand = false;
        }
        else
        {
            bool isOr = false;

            if (s[i] == '&' || s[i] == '|')
            {
                const char ch = s[i++];
                if (i < s.size() && s[i] == ch)
                    ++i;
                isOr = (ch == '|');
            }
            else if (isalpha((unsigned char)s[i]))
            {
                const size_t start = i;
                while (i < s.size() && isalpha((unsigned char)s[i])) ++i;

                std::string word;
                for (size_t k = start; k < i; ++k)
                    word += (char)tolower((unsigned char)s[k]);

                if (word == "and")
                    isOr = false;
                else if (word == "or")
                    isOr = true;
                else
                    return false;
            }
            else
            {
                return false;
            }

            ops.push_back(isOr);
            wantOperand = true;
        }
    }

    if (wantOperand || wantIndex != count + 1)
        return false;
    if ((int)ops.size() != gapCount)
        return false;

    gapsOut.swap(ops);
    return true;
}

std::string BuildChain(const std::vector<bool>& gaps)
{
    std::string s = "1";
    for (size_t i = 0; i < gaps.size(); ++i)
    {
        s += gaps[i] ? " or " : " and ";
        s += IntToStr((int)(i + 2));
    }
    return s;
}

std::string StoredExpression(const std::vector<bool>& gaps)
{
    for (size_t i = 0; i < gaps.size(); ++i)
    {
        if (gaps[i])
            return BuildChain(gaps);
    }
    return std::string();
}

std::string DescribeEvent(const EventParams& ev)
{
    std::string text(ExtraWindow::GetEventDisplayName(ev.EventNum, -1, false).c_str());

    std::string params;
    const int slots = ev.P3Enabled ? 3 : 2;
    for (int i = 0; i < slots && i < 3; ++i)
    {
        if (ev.Params[i].empty() || ev.Params[i].compare("0") == 0)
            continue;
        if (!params.empty())
            params += ", ";
        params += ev.Params[i].c_str();
    }

    if (!params.empty())
    {
        text += "  (";
        text += params;
        text += ")";
    }
    return text;
}

void SyncGapButton(LogicCtx* c, int g)
{
    if (g < 0 || g >= (int)c->GapButtons.size())
        return;
    SetWindowTextA(c->GapButtons[g],
        c->Gaps[g] ? T("or", kZhOr).c_str() : T("and", kZhAnd).c_str());
}

void SyncExpression(LogicCtx* c)
{
    if (!c->Expr)
        return;

    std::string text = BuildChain(c->Gaps);

    bool anyOr = false;
    for (size_t i = 0; i < c->Gaps.size(); ++i)
        anyOr = anyOr || c->Gaps[i];

    if (!anyOr && !c->Gaps.empty())
        text += T("    (default: all must hold)", kZhDefaultNote);

    SetWindowTextA(c->Expr, text.c_str());
}

void LayoutView(LogicCtx* c)
{
    if (!c->View)
        return;

    RECT rc{};
    GetClientRect(c->View, &rc);
    c->ViewH = rc.bottom;
    const int width = rc.right;

    int maxScroll = c->ContentH - c->ViewH;
    if (maxScroll < 0)
        maxScroll = 0;

    if (c->ScrollPos > maxScroll)
        c->ScrollPos = maxScroll;
    if (c->ScrollPos < 0)
        c->ScrollPos = 0;

    if (c->Scroll)
    {
        if (maxScroll > 0)
        {
            ShowWindow(c->Scroll, SW_SHOW);
            SetScrollRange(c->Scroll, SB_VERT, 0, maxScroll, TRUE);
            SetScrollPos(c->Scroll, SB_VERT, c->ScrollPos, TRUE);
        }
        else
        {
            ShowWindow(c->Scroll, SW_HIDE);
        }
    }

    for (int i = 0; i < (int)c->RowIndex.size(); ++i)
    {
        const int y = PAD + i * UNIT_H - c->ScrollPos;
        const bool visible = (y + ROW_H > 0) && (y < c->ViewH);

        ShowWindow(c->RowIndex[i], visible ? SW_SHOW : SW_HIDE);
        ShowWindow(c->RowText[i], visible ? SW_SHOW : SW_HIDE);

        if (visible)
        {
            SetWindowPos(c->RowIndex[i], nullptr, PAD, y, 16, ROW_H - 3,
                SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowPos(c->RowText[i], nullptr, TEXT_LEFT, y, width - TEXT_LEFT - PAD, ROW_H - 3,
                SWP_NOZORDER | SWP_NOACTIVATE);
        }

        if (i < (int)c->GapButtons.size())
        {
            const int by = PAD + i * UNIT_H + ROW_H - c->ScrollPos;
            const bool btnVisible = (by + GAP_H > 0) && (by < c->ViewH);

            ShowWindow(c->GapButtons[i], btnVisible ? SW_SHOW : SW_HIDE);

            if (btnVisible)
            {
                SetWindowPos(c->GapButtons[i], nullptr, TEXT_LEFT, by, 40, GAP_H - 2,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }
}

void ScrollBy(LogicCtx* c, int dy)
{
    if (!c)
        return;
    c->ScrollPos += dy;
    LayoutView(c);
}

std::string Title()
{
    return T("Event logic", kZhTitle);
}

// The dialog template carries English captions, so they are re-applied here on
// every open. A language switch in the Options dialog is therefore picked up
// without touching the .rc and without restarting the editor.
void LocalizeChrome(HWND hDlg)
{
    SetWindowTextA(hDlg, Title().c_str());

    if (HWND h = GetDlgItem(hDlg, IDC_LOGIC_HINT))
        SetWindowTextA(h, T("Click the button between two conditions to switch AND / OR.", kZhHint).c_str());

    if (HWND h = GetDlgItem(hDlg, 3005))
        SetWindowTextA(h, T("Expression:", kZhExprLabel).c_str());

    if (HWND h = GetDlgItem(hDlg, IDC_LOGIC_RESET))
        SetWindowTextA(h, T("All and", kZhAllAnd).c_str());

    // OK / Cancel reuse the generic strings of the language pack when it has
    // them, so this dialog reads like the rest of the editor.
    FString buffer;
    if (Translations::GetTranslationItem("OK", buffer))
        SetDlgItemText(hDlg, IDOK, buffer);
    else
        SetDlgItemText(hDlg, IDOK, T("OK", kZhOK).c_str());

    if (Translations::GetTranslationItem("Cancel", buffer))
        SetDlgItemText(hDlg, IDCANCEL, buffer);
    else
        SetDlgItemText(hDlg, IDCANCEL, T("Cancel", kZhCancel).c_str());
}

void ShowHelp(HWND hDlg)
{
    MessageBoxA(hDlg, T(kEnHelp, kZhHelp).c_str(), Title().c_str(), MB_OK | MB_ICONINFORMATION);
}

LRESULT CALLBACK ViewProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    LogicCtx* c = (LogicCtx*)GetWindowLongPtr(hWnd, GWLP_USERDATA);

    switch (msg)
    {
    case WM_COMMAND:
        // Row buttons live inside this view, so their notifications land here
        // first. The dialog owns the handlers, hand them over unchanged.
        return SendMessage(GetParent(hWnd), WM_COMMAND, wParam, lParam);

    case WM_MOUSEWHEEL:
        if (c)
            return SendMessage(GetParent(hWnd), WM_MOUSEWHEEL, wParam, lParam);
        break;

    case WM_ERASEBKGND:
    {
        RECT rc{};
        GetClientRect(hWnd, &rc);
        FillRect((HDC)wParam, &rc, GetSysColorBrush(COLOR_3DFACE));
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wParam, GetSysColor(COLOR_3DFACE));
        return (LRESULT)GetSysColorBrush(COLOR_3DFACE);
    }

    return CallWindowProc(ViewProcOld, hWnd, msg, wParam, lParam);
}

void BuildControls(HWND hDlg, LogicCtx* c)
{
    c->View = GetDlgItem(hDlg, IDC_LOGIC_VIEW);
    c->Scroll = GetDlgItem(hDlg, IDC_LOGIC_SCROLL);
    c->Expr = GetDlgItem(hDlg, IDC_LOGIC_EXPR);
    c->Hint = GetDlgItem(hDlg, IDC_LOGIC_HINT);

    const HINSTANCE hInst = (HINSTANCE)(INT_PTR)GetWindowLongPtr(hDlg, GWLP_HINSTANCE);
    const HFONT font = (HFONT)SendMessage(hDlg, WM_GETFONT, 0, 0);

    SetWindowLongPtr(c->View, GWLP_USERDATA, (LONG_PTR)c);
    ViewProcOld = (WNDPROC)SetWindowLongPtr(c->View, GWLP_WNDPROC, (LONG_PTR)ViewProc);

    const int count = (int)c->Trig->Events.size();

    for (int i = 0; i < count; ++i)
    {
        const std::string num = IntToStr(i + 1) + ".";

        HWND hIndex = CreateWindowExA(0, "STATIC", num.c_str(),
            WS_CHILD | SS_RIGHT, 0, 0, 10, 10, c->View, nullptr, hInst, nullptr);

        const std::string text = DescribeEvent(c->Trig->Events[i]);
        HWND hText = CreateWindowExA(0, "STATIC", text.c_str(),
            WS_CHILD | SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 0, 0, 10, 10,
            c->View, nullptr, hInst, nullptr);

        SendMessage(hIndex, WM_SETFONT, (WPARAM)font, TRUE);
        SendMessage(hText, WM_SETFONT, (WPARAM)font, TRUE);

        c->RowIndex.push_back(hIndex);
        c->RowText.push_back(hText);
    }

    for (int g = 0; g < (int)c->Gaps.size(); ++g)
    {
        const std::string gapLabel = c->Gaps[g] ? T("or", kZhOr) : T("and", kZhAnd);
        HWND hBtn = CreateWindowExA(0, "BUTTON", gapLabel.c_str(),
            WS_CHILD | BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 10, 10,
            c->View, (HMENU)(INT_PTR)(IDC_ROW_BUTTON_BASE + g), hInst, nullptr);

        SendMessage(hBtn, WM_SETFONT, (WPARAM)font, TRUE);
        c->GapButtons.push_back(hBtn);
    }

    // Last row has no joint below it.
    c->ContentH = PAD * 2 + count * UNIT_H - (count > 0 ? GAP_H : 0);

    if (c->Advanced && c->Hint)
    {
        SetWindowTextA(c->Hint, T(
            "Saved expression uses parentheses or NOT; shown as a plain AND chain, replaced on OK.",
            kZhAdvanced).c_str());
    }

    SyncExpression(c);
    LayoutView(c);
}

INT_PTR CALLBACK LogicDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    LogicCtx* c = (LogicCtx*)GetWindowLongPtr(hDlg, GWLP_USERDATA);

    switch (msg)
    {
    case WM_INITDIALOG:
        c = (LogicCtx*)lParam;
        SetWindowLongPtr(hDlg, GWLP_USERDATA, (LONG_PTR)c);
        LocalizeChrome(hDlg);
        BuildControls(hDlg, c);
        return TRUE;

    case WM_COMMAND:
    {
        if (!c)
            break;

        const int id = LOWORD(wParam);

        if (id >= IDC_ROW_BUTTON_BASE && id < IDC_ROW_BUTTON_BASE + (int)c->GapButtons.size())
        {
            if (HIWORD(wParam) == BN_CLICKED)
            {
                const int g = id - IDC_ROW_BUTTON_BASE;
                c->Gaps[g] = !c->Gaps[g];
                SyncGapButton(c, g);
                SyncExpression(c);
            }
            return TRUE;
        }

        if (id == IDC_LOGIC_RESET && HIWORD(wParam) == BN_CLICKED)
        {
            for (int g = 0; g < (int)c->Gaps.size(); ++g)
            {
                c->Gaps[g] = false;
                SyncGapButton(c, g);
            }
            SyncExpression(c);
            return TRUE;
        }

        if (id == IDC_LOGIC_HELP && HIWORD(wParam) == BN_CLICKED)
        {
            ShowHelp(hDlg);
            return TRUE;
        }

        if (id == IDOK)
        {
            if (c->Advanced)
            {
                const char kEnConfirm[] =
                    "The expression stored in this map is not a plain AND/OR chain "
                    "(it uses parentheses or NOT).\r\n"
                    "\r\n"
                    "Continue and replace it with the chain shown in the list?";
                const int answer = MessageBoxA(hDlg, T(kEnConfirm, kZhConfirm).c_str(),
                    Title().c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
                if (answer != IDYES)
                    return TRUE;
            }

            const std::string stored = StoredExpression(c->Gaps);
            c->Trig->EventLogic = stored.c_str();
            EndDialog(hDlg, IDOK);
            return TRUE;
        }

        if (id == IDCANCEL)
        {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }

        break;
    }

    case WM_VSCROLL:
    {
        if (!c || (HWND)lParam != c->Scroll)
            break;

        int pos = c->ScrollPos;
        switch (LOWORD(wParam))
        {
        case SB_LINEUP:
            pos -= UNIT_H;
            break;
        case SB_LINEDOWN:
            pos += UNIT_H;
            break;
        case SB_PAGEUP:
            pos -= c->ViewH - UNIT_H;
            break;
        case SB_PAGEDOWN:
            pos += c->ViewH - UNIT_H;
            break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK:
            pos = HIWORD(wParam);
            break;
        case SB_TOP:
            pos = 0;
            break;
        case SB_BOTTOM:
            pos = 0x7FFF;
            break;
        default:
            break;
        }

        c->ScrollPos = pos;
        LayoutView(c);
        return TRUE;
    }

    case WM_MOUSEWHEEL:
        if (!c)
            break;
        ScrollBy(c, -GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA * UNIT_H);
        return TRUE;

    case WM_CLOSE:
        EndDialog(hDlg, IDCANCEL);
        return TRUE;
    }

    return FALSE;
}
} // namespace

bool CTriggerLogicDlg::Show(HWND hParent, Trigger* trigger)
{
    if (!trigger)
        return false;

    if (trigger->Events.empty())
    {
        MessageBoxA(hParent, T(
            "This trigger has no events yet. Add the events first, then describe how they combine.",
            kZhNoEvents).c_str(),
            Title().c_str(), MB_OK | MB_ICONINFORMATION);
        return false;
    }

    LogicCtx ctx;
    ctx.Trig = trigger;
    ctx.Advanced = !ParseFlat(trigger->EventLogic.c_str(), (int)trigger->Events.size(), ctx.Gaps);

    const INT_PTR result = DialogBoxParamA(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCEA(IDD_TRIGGER_LOGIC),
        hParent,
        LogicDlgProc,
        (LPARAM)&ctx);

    return result == IDOK;
}
