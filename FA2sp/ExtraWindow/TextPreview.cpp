#include "FA2PP.h"
#include "TextPreview.h"
#include "../FA2sp.h"
#include "../Helpers/FString.h"
#include "../Helpers/MultimapHelper.h"
#include "Common.h"

#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <list>
#include <map>
#include <string>
#include <vector>

// ===========================================================================
// 演示字幕（触发器动作 526 的 P3/P4/P5 旁的箭头按钮）
//
// 目标：**复刻 FallingStars.dll 的 FS::ColoredSubtitle**，不是另写一套动画。
// 所有配置、常量、算法都对着 src/Misc/ColoredSubtitle.cpp 抄，改那边的规则时
// 这里必须同步。
//
// ── 配置来源（与 DLL 完全同一套）────────────────────────────────────────
//   rules.ini / rulesmd.ini
//     [TextEffects]            ; 旧写法：序号 = 效果名
//       1=RedCOD
//     [RedCOD]                 ; 效果段
//       TextColourRGB=230,40,40
//       TextBlinking=no
//       TextComein=UpToDown
//     [TextEffects] 还可写全局 TextComein 兜底
//
//     [文本效果]               ; 新写法：单节内联（TextEffectDefs 等价）
//       TextComein=UpToDown    ; 全局参数
//       BlinkPeriod=24
//       DecodeFrames=30
//       TTL=300
//       1=RedCOD,230,40,40,no,UpToDown
//
// ── 与 DLL 对齐的行为 ───────────────────────────────────────────────────
//   · 行内注释清洗：`1=RedCOD  ; 说明` 取 ';' 之前 —— DLL 的 CleanToken
//   · 括号分段染色：() / [] / <> 各自一种效果，未括起固定纯白，括号不绘制
//   · TextBlinking=yes：由基准色生成 7 色色相均布表，相邻色连续插值循环
//   · 四种出场：None（打字机）/ Fading（淡入淡出）/ UpToDown（下移轮播）/
//     Random（故障解码，从左到右依次显现）
//   · UpToDown 让位：新字幕进场时，在场字幕下移一个行位并同步渐隐
//
// ── 与 DLL 的已知差异（有意为之）──────────────────────────────────────
//   · 位置：地编没有游戏视口，锚点固定在【屏幕工作区中央】（需求要求居中）；
//     DLL 是左侧或底部五分之一处。
//   · TTL：DLL 读 RulesClass+0x14C0（MessageDuration）；地编取不到，
//     未配置时用 180 帧（3 秒）便于观察。配了 [文本效果].TTL 就按配置走。
//   · 音效：地编无 VocClass 上下文，不播提示音/打字音。
// ===========================================================================
namespace TextPreview
{
    void Stop(); // 前置声明

namespace
{
    constexpr UINT_PTR kTimerId = 0xA702;
    constexpr UINT kTickMs = 16;          // 60fps
    constexpr int  kDemoTtl = 180;        // 未配置 TTL 时的演示时长（3 秒）
    constexpr int  kPadX = 16;            // 黑底左右内边距
    constexpr int  kPadY = 7;             // 黑底上下内边距

    enum ComeinMode
    {
        ComeinNone = 0,
        ComeinFading = 1,
        ComeinUpToDown = 2,
        ComeinRandom = 3,
    };

    // ------------------------------------------------------------------
    // 动画参数：默认值 = DLL 的 AnimCfg，可由 [文本效果] 覆盖
    // ------------------------------------------------------------------
    struct AnimCfg
    {
        int BlinkPeriod = 24;
        int DecodeFrames = 30;
        int TypeSpeed = 1;
        int FadeIn = 12;
        int FadeOut = 12;
        int TTL = 0;
        int UpDownDrop = 18;
        int UpDownLine = 18;
        int UpDownFadeIn = 10;
        int UpDownOutFrames = 8;
        int LeaveStep = 3;
    };
    AnimCfg s_cfg;

    void SanitizeCfg()
    {
        auto cl = [](int& v, int lo, int hi) { if (v < lo) v = lo; if (v > hi) v = hi; };
        cl(s_cfg.BlinkPeriod, 1, 3600);
        cl(s_cfg.DecodeFrames, 1, 3600);
        cl(s_cfg.TypeSpeed, 1, 240);
        cl(s_cfg.FadeIn, 1, 3600);
        cl(s_cfg.FadeOut, 1, 3600);
        cl(s_cfg.TTL, 0, 36000);
        cl(s_cfg.UpDownDrop, 0, 400);
        cl(s_cfg.UpDownLine, 0, 400);
        cl(s_cfg.UpDownFadeIn, 1, 3600);
        cl(s_cfg.UpDownOutFrames, 1, 240);
        cl(s_cfg.LeaveStep, 0, 120);
    }

    // ------------------------------------------------------------------
    // 效果表
    // ------------------------------------------------------------------
    struct EffectDef
    {
        std::string name;
        COLORREF color = RGB(255, 255, 255);
        bool blink = false;
        int comein = ComeinNone;
        COLORREF pal[7] = { RGB(255, 255, 255) };
    };

    std::map<int, EffectDef> s_effects;
    int  s_globalComein = ComeinNone;
    bool s_cfgLoaded = false;

    // 节名：ASCII 别名 + 中文名（GBK / UTF-8 两种存档编码）
    const char* kSecAliases[] = {
        "TextEffectDefs",
        "\xCE\xC4\xB1\xBE\xD0\xA7\xB9\xFB",                        // 文本效果 (GBK)
        "\xE6\x96\x87\xE6\x9C\xAC\xE6\x95\x88\xE6\x9E\x9C",        // 文本效果 (UTF-8)
    };

    HWND s_tickWnd = nullptr;
    HFONT s_font = nullptr;
    bool s_classRegistered = false;

    // ------------------------------------------------------------------
    // 字符串工具：与 DLL 的 CleanToken 语义一致
    // ------------------------------------------------------------------
    std::string CleanToken(const char* p)
    {
        if (!p)
            return std::string();
        std::string s(p);
        const size_t semi = s.find(';');   // CCINIClass / CINI 都不剥行内注释
        if (semi != std::string::npos)
            s.erase(semi);
        const size_t b = s.find_first_not_of(" \t");
        if (b == std::string::npos)
            return std::string();
        const size_t e = s.find_last_not_of(" \t");
        return s.substr(b, e - b + 1);
    }

    std::vector<std::string> SplitComma(const std::string& v, int maxN)
    {
        std::vector<std::string> out;
        size_t start = 0;
        while (static_cast<int>(out.size()) < maxN)
        {
            size_t comma = v.find(',', start);
            size_t semi = v.find(';', start);
            size_t endp = v.size();
            if (comma != std::string::npos && comma < endp) endp = comma;
            if (semi != std::string::npos && semi < endp)   endp = semi;
            std::string seg = v.substr(start, endp - start);
            const size_t b = seg.find_first_not_of(" \t");
            const size_t e = seg.find_last_not_of(" \t");
            out.push_back(b == std::string::npos ? std::string() : seg.substr(b, e - b + 1));
            if (comma == std::string::npos || comma >= v.size())
                break;
            start = comma + 1;
        }
        return out;
    }

    int ParseIntClamped(const std::string& s, int def, int lo, int hi)
    {
        if (s.empty())
            return def;
        int v = atoi(s.c_str());
        if (v < lo) v = lo;
        if (v > hi) v = hi;
        return v;
    }

    bool ParseBoolStr(const std::string& s)
    {
        if (s.empty())
            return false;
        if (_stricmp(s.c_str(), "yes") == 0 || _stricmp(s.c_str(), "true") == 0)
            return true;
        if (_stricmp(s.c_str(), "no") == 0 || _stricmp(s.c_str(), "false") == 0)
            return false;
        return atoi(s.c_str()) != 0;
    }

    int ParseComein(const std::string& s)
    {
        if (s.empty())
            return ComeinNone;
        if (_stricmp(s.c_str(), "Fading") == 0)   return ComeinFading;
        if (_stricmp(s.c_str(), "UpToDown") == 0) return ComeinUpToDown;
        if (_stricmp(s.c_str(), "Random") == 0)   return ComeinRandom;
        return ComeinNone;
    }

    inline unsigned char ClampByte(int v)
    {
        return static_cast<unsigned char>(v < 0 ? 0 : (v > 255 ? 255 : v));
    }

    COLORREF ParseRgb(const std::string& s, COLORREF def)
    {
        if (s.empty())
            return def;
        int v[3] = { 255, 255, 255 };
        const char* q = s.c_str();
        for (int i = 0; i < 3 && *q; ++i)
        {
            v[i] = atoi(q);
            while (*q && *q != ',') ++q;
            if (*q == ',') ++q;
        }
        return RGB(ClampByte(v[0]), ClampByte(v[1]), ClampByte(v[2]));
    }

    // ------------------------------------------------------------------
    // 颜色：由基准 RGB 生成 7 个色相均布色（与 BuildBlinkPalette 同算法）
    // ------------------------------------------------------------------
    void RgbToHsv(float r, float g, float b, float& h, float& s, float& v)
    {
        r /= 255.0f; g /= 255.0f; b /= 255.0f;
        const float mx = (r > g ? (r > b ? r : b) : (g > b ? g : b));
        const float mn = (r < g ? (r < b ? r : b) : (g < b ? g : b));
        const float d = mx - mn;
        v = mx;
        s = (mx <= 0.0f) ? 0.0f : d / mx;
        if (d <= 0.0f) { h = 0.0f; return; }
        if (mx == r)      h = (g - b) / d + (g < b ? 6.0f : 0.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else              h = (r - g) / d + 4.0f;
        h *= 60.0f;
        if (h < 0.0f) h += 360.0f;
        if (h >= 360.0f) h -= 360.0f;
    }

    void HsvToRgb(float h, float s, float v, float& r, float& g, float& b)
    {
        const float c = v * s;
        const float hp = h / 60.0f;
        const float x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f));
        float rp = 0, gp = 0, bp = 0;
        if (hp < 1.0f)      { rp = c; gp = x; }
        else if (hp < 2.0f) { rp = x; gp = c; }
        else if (hp < 3.0f) { gp = c; bp = x; }
        else if (hp < 4.0f) { gp = x; bp = c; }
        else if (hp < 5.0f) { rp = x; bp = c; }
        else                { rp = c; bp = x; }
        const float m = v - c;
        r = rp + m; g = gp + m; b = bp + m;
    }

    void BuildPalette(COLORREF base, COLORREF* pal)
    {
        const unsigned char br = GetRValue(base);
        const unsigned char bg = GetGValue(base);
        const unsigned char bb = GetBValue(base);

        float h, s, v;
        RgbToHsv(br, bg, bb, h, s, v);
        if (s < 0.12f)
        {
            // 灰阶基准色相旋转无意义 → 固定彩虹 7 色（与 DLL 完全一致）
            static const unsigned char rainbow[7][3] = {
                { 255,  64,  64 }, { 255, 150,  40 }, { 240, 230,  60 },
                {  60, 210,  90 }, {  60, 210, 230 }, { 120,  80, 255 },
                { 200,  90, 230 } };
            for (int i = 0; i < 7; ++i)
                pal[i] = RGB(rainbow[i][0], rainbow[i][1], rainbow[i][2]);
            return;
        }
        if (s < 0.40f) s = 0.60f;
        if (v < 0.40f) v = 0.85f; else if (v > 0.97f) v = 0.92f;
        for (int i = 0; i < 7; ++i)
        {
            float hi = h + i * (360.0f / 7.0f);
            if (hi >= 360.0f) hi -= 360.0f;
            float r, g, b;
            HsvToRgb(hi, s, v, r, g, b);
            pal[i] = RGB(
                ClampByte(static_cast<int>(r * 255.0f + 0.5f)),
                ClampByte(static_cast<int>(g * 255.0f + 0.5f)),
                ClampByte(static_cast<int>(b * 255.0f + 0.5f)));
        }
    }

    inline float SmoothStep(float t)
    {
        if (t <= 0.0f) return 0.0f;
        if (t >= 1.0f) return 1.0f;
        return t * t * (3.0f - 2.0f * t);
    }

    // ------------------------------------------------------------------
    // 配置加载：先旧写法 [TextEffects] + 效果段，再新写法 [文本效果] 覆盖
    // ------------------------------------------------------------------
    void FillFromSection(const std::string& name, EffectDef& e)
    {
        e.color = RGB(255, 255, 255);
        e.blink = false;
        e.comein = ComeinNone;

        ppmfc::CString sec(name.c_str());
        auto map = Variables::Rules.GetSection(sec);
        if (map.empty())
            return;

        e.color = ParseRgb(CleanToken(Variables::Rules.GetString(sec, "TextColourRGB", "").GetString()),
            RGB(255, 255, 255));
        e.blink = Variables::Rules.GetBool(sec, "TextBlinking", false);
        e.comein = ParseComein(CleanToken(Variables::Rules.GetString(sec, "TextComein", "").GetString()));
    }

    /// <summary>找到「文本效果」节的第一个可用别名；没有则返回空串。</summary>
    std::string FindEffectSection()
    {
        for (const char* a : kSecAliases)
        {
            ppmfc::CString s(a);
            if (!Variables::Rules.GetSection(s).empty())
                return std::string(a);
        }
        return std::string();
    }

    void LoadConfig()
    {
        if (s_cfgLoaded)
            return;
        s_cfgLoaded = true;

        s_effects.clear();
        s_globalComein = ComeinNone;

        // ── 旧写法 ──
        s_globalComein = ParseComein(
            CleanToken(Variables::Rules.GetString("TextEffects", "TextComein", "").GetString()));

        auto oldSec = Variables::Rules.GetSection("TextEffects");
        for (const auto& kv : oldSec)
        {
            const std::string key = kv.first.GetString();
            if (_stricmp(key.c_str(), "TextComein") == 0)
                continue;

            const std::string name = CleanToken(kv.second.GetString());
            if (name.empty())
                continue;

            const int num = atoi(key.c_str());
            if (num < 1)
                continue;

            EffectDef e;
            e.name = name;
            FillFromSection(name, e);
            BuildPalette(e.color, e.pal);
            s_effects[num] = e;
        }

        // ── 新写法：单节内联 ──
        const std::string secName = FindEffectSection();
        if (!secName.empty())
        {
            ppmfc::CString sec(secName.c_str());

            s_cfg.BlinkPeriod = Variables::Rules.GetInteger(sec, "BlinkPeriod", s_cfg.BlinkPeriod);
            s_cfg.DecodeFrames = Variables::Rules.GetInteger(sec, "DecodeFrames", s_cfg.DecodeFrames);
            s_cfg.TypeSpeed = Variables::Rules.GetInteger(sec, "TypeSpeed", s_cfg.TypeSpeed);
            s_cfg.FadeIn = Variables::Rules.GetInteger(sec, "FadeIn", s_cfg.FadeIn);
            s_cfg.FadeOut = Variables::Rules.GetInteger(sec, "FadeOut", s_cfg.FadeOut);
            s_cfg.TTL = Variables::Rules.GetInteger(sec, "TTL", s_cfg.TTL);
            s_cfg.UpDownDrop = Variables::Rules.GetInteger(sec, "UpDownDrop", s_cfg.UpDownDrop);
            s_cfg.UpDownLine = Variables::Rules.GetInteger(sec, "UpDownLine", s_cfg.UpDownLine);
            s_cfg.UpDownFadeIn = Variables::Rules.GetInteger(sec, "UpDownFadeIn", s_cfg.UpDownFadeIn);
            s_cfg.UpDownOutFrames = Variables::Rules.GetInteger(sec, "UpDownOutFrames", s_cfg.UpDownOutFrames);
            s_cfg.LeaveStep = Variables::Rules.GetInteger(sec, "LeaveStep", s_cfg.LeaveStep);

            const std::string gc = CleanToken(Variables::Rules.GetString(sec, "TextComein", "").GetString());
            if (!gc.empty())
                s_globalComein = ParseComein(gc);

            auto map = Variables::Rules.GetSection(sec);
            for (const auto& kv : map)
            {
                const std::string key = kv.first.GetString();
                const int num = atoi(key.c_str());
                if (num < 1)
                    continue;

                const std::string val = CleanToken(kv.second.GetString());
                if (val.empty())
                    continue;

                const std::vector<std::string> seg = SplitComma(val, 6);
                if (seg.empty() || seg[0].empty())
                    continue;

                EffectDef e;
                e.name = seg[0];
                FillFromSection(e.name, e);           // 先以同名效果段为基线
                if (seg.size() >= 4 && !seg[1].empty())
                {
                    const std::string rgb = seg[1] + "," + seg[2] + "," + seg[3];
                    e.color = ParseRgb(rgb, e.color);
                }
                if (seg.size() >= 5 && !seg[4].empty())
                    e.blink = ParseBoolStr(seg[4]);
                if (seg.size() >= 6 && !seg[5].empty())
                    e.comein = ParseComein(seg[5]);

                BuildPalette(e.color, e.pal);
                s_effects[num] = e;
            }
        }

        SanitizeCfg();
    }

    // ------------------------------------------------------------------
    // 绘制分段：与 DLL 的 SegColor + 括号解析同构
    // ------------------------------------------------------------------
    enum SegKind
    {
        SegDefault = -1,   // 未括起 → 固定纯白
        SegParen = 1,      // ()
        SegBracket = 2,    // []
        SegAngle = 3,      // <>
    };

    struct Segment
    {
        const wchar_t* p = nullptr;
        int len = 0;
        int offset = 0;    // 在完整文本里的字符下标（打字机 / 乱码节奏用）
        int kind = SegDefault;
        int width = 0;
    };

    int MeasureW(const wchar_t* s, int n)
    {
        if (!s || n <= 0)
            return 0;
        HDC hdc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(hdc, s_font);
        SIZE sz{};
        GetTextExtentPoint32W(hdc, s, n, &sz);
        SelectObject(hdc, old);
        ReleaseDC(nullptr, hdc);
        return sz.cx;
    }

    int TextHeight()
    {
        HDC hdc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(hdc, s_font);
        TEXTMETRICW tm{};
        GetTextMetricsW(hdc, &tm);
        SelectObject(hdc, old);
        ReleaseDC(nullptr, hdc);
        return tm.tmHeight;
    }

    void EnsureFont()
    {
        if (s_font)
            return;
        s_font = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    }

    // ------------------------------------------------------------------
    // 单条演示条目 = 一个独立分层窗口
    // ------------------------------------------------------------------
    struct DemoEntry
    {
        HWND hwnd = nullptr;
        std::wstring text;          // 含括号标记（括号本身不绘制）
        std::vector<Segment> segs;  // 解析后的可见段
        int comein = ComeinNone;

        COLORREF color = RGB(255, 255, 255);
        COLORREF pal[7] = { RGB(255, 255, 255) };
        bool blink = false;

        int age = 0;
        int ttl = 0;
        int maxTtl = 0;
        int reveal = 0;
        int typeTimer = 0;

        int fade = 100;             // 0..100
        int y = 0;                  // 当前窗口 Y
        int targetY = 0;            // UpToDown 锚点 Y
        bool leaving = false;
        int leaveOffset = 0;

        unsigned seed = 0x1234567u;

        int winW = 0;
        int winH = 0;
        int textW = 0;
        int textH = 0;
    };

    std::list<DemoEntry> s_entries;
    int s_anchorX = 0;   // 居中后窗口左上角 X
    int s_anchorY = 0;   // 居中后窗口左上角 Y
    int s_effect = 0;    // 最近一次演示的效果序号（toggle 判定）
    int s_bracket = 0;   // 最近一次演示的括号位（1/2/3）

    void LayoutEntry(DemoEntry& e)
    {
        e.textH = TextHeight();
        int totalW = 0;
        for (auto& sg : e.segs)
        {
            sg.width = MeasureW(sg.p, sg.len);
            totalW += sg.width;
        }
        e.textW = totalW;
        e.winW = totalW + kPadX * 2;
        e.winH = e.textH + kPadY * 2;
    }

    /// <summary>把整段文本按括号拆成可见段（括号永不绘制），与 DLL 的解析一致。</summary>
    void BuildSegments(DemoEntry& e)
    {
        e.segs.clear();
        const wchar_t* base = e.text.c_str();
        const wchar_t* p = base;
        const wchar_t* segStart = base;

        while (*p && e.segs.size() < 31)
        {
            int kind = 0;
            const wchar_t* close = nullptr;
            const wchar_t openCh = p[0];

            if (openCh == L'(' || openCh == L'\uFF08')
            {
                close = wcschr(p + 1, (openCh == L'(') ? L')' : L'\uFF09');
                if (close) kind = SegParen;
            }
            else if (openCh == L'<' || openCh == L'\u300A')
            {
                close = wcschr(p + 1, (openCh == L'<') ? L'>' : L'\u300B');
                if (close) kind = SegAngle;
            }
            else if (openCh == L'[' || openCh == L'\u3010')
            {
                close = wcschr(p + 1, (openCh == L'[') ? L']' : L'\u3011');
                if (close) kind = SegBracket;
            }

            if (close)
            {
                if (p > segStart)
                {
                    Segment s;
                    s.p = segStart;
                    s.len = static_cast<int>(p - segStart);
                    s.offset = static_cast<int>(segStart - base);
                    s.kind = SegDefault;
                    e.segs.push_back(s);
                }
                if (close > p + 1)
                {
                    Segment s;
                    s.p = p + 1;
                    s.len = static_cast<int>(close - p - 1);
                    s.offset = static_cast<int>(p + 1 - base);
                    s.kind = kind;
                    e.segs.push_back(s);
                }
                p = close + 1;
                segStart = p;
                continue;
            }
            ++p;
        }
        if (p > segStart)
        {
            Segment s;
            s.p = segStart;
            s.len = static_cast<int>(p - segStart);
            s.offset = static_cast<int>(segStart - base);
            s.kind = SegDefault;
            e.segs.push_back(s);
        }
    }

    COLORREF SegColor(const DemoEntry& e, int kind)
    {
        if (kind == SegDefault)
            return RGB(255, 255, 255);   // 未括起固定纯白（与 DLL 一致）

        if (!e.blink)
            return e.color;

        float pos = std::fmod(static_cast<float>(e.age) / static_cast<float>(s_cfg.BlinkPeriod), 7.0f);
        if (pos < 0.0f) pos += 7.0f;
        const int i0 = static_cast<int>(pos);
        const float f = pos - static_cast<float>(i0);
        const int i1 = (i0 + 1) % 7;
        return RGB(
            ClampByte(static_cast<int>(GetRValue(e.pal[i0]) * (1.0f - f) + GetRValue(e.pal[i1]) * f + 0.5f)),
            ClampByte(static_cast<int>(GetGValue(e.pal[i0]) * (1.0f - f) + GetGValue(e.pal[i1]) * f + 0.5f)),
            ClampByte(static_cast<int>(GetBValue(e.pal[i0]) * (1.0f - f) + GetBValue(e.pal[i1]) * f + 0.5f)));
    }

    // Random：半宽 ASCII / 全宽汉字两套故障池，按字宽分流避免乱码跳版
    const wchar_t* kGlitchHalf =
        L"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
        L"#@$%&*+=<>/|~^!?.:;";
    const wchar_t* kGlitchFull =
        L"的一是不了人我在有他这为之大来以个中上们到说国和地也子时道出"
        L"而要于就下得可你年生自会那后能对着事其里所去行过家十用发天如"
        L"然作方成者多日都三小军二无同么经法当长面问政明力现十点争很永"
        L"※◎◇◆■□▲△★☆§±×÷≈≠∈∑√∞";

    inline unsigned ScrambleHash(unsigned a, unsigned b, unsigned c)
    {
        unsigned h = a * 374761393u + b * 668265263u + c * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }

    wchar_t ScrambleChar(wchar_t real, unsigned seed, int gi, int total, int age)
    {
        const int deadline = (total > 0) ? (s_cfg.DecodeFrames * (gi + 1)) / total : 0;
        if (age >= deadline)
            return real;
        if (real == L' ' || real == L'\t' || real == L'\u3000')
            return real;
        const bool full = real >= 0x2E80;
        const wchar_t* pool = full ? kGlitchFull : kGlitchHalf;
        const int n = static_cast<int>(wcslen(pool));
        return pool[ScrambleHash(seed, static_cast<unsigned>(gi), static_cast<unsigned>(age)) % n];
    }

    LRESULT CALLBACK EntryProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        DemoEntry* pe = reinterpret_cast<DemoEntry*>(GetWindowLongPtrA(hWnd, GWLP_USERDATA));

        switch (msg)
        {
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            RECT rc;
            GetClientRect(hWnd, &rc);

            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);

            HBRUSH bg = CreateSolidBrush(RGB(0, 0, 0));
            FillRect(mem, &rc, bg);
            DeleteObject(bg);

            SetBkMode(mem, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(mem, s_font);

            if (pe)
            {
                const int y = kPadY;
                int x = kPadX;
                const int totalLen = static_cast<int>(pe->text.size());

                for (const auto& sg : pe->segs)
                {
                    SetTextColor(mem, SegColor(*pe, sg.kind));

                    if (pe->comein == ComeinRandom)
                    {
                        // 故障解码：整段始终占位，未解码的位显示乱码
                        std::wstring disp;
                        disp.reserve(sg.len);
                        for (int c = 0; c < sg.len; ++c)
                            disp.push_back(ScrambleChar(sg.p[c], pe->seed,
                                sg.offset + c, totalLen, pe->age));
                        TextOutW(mem, x, y, disp.c_str(), sg.len);
                    }
                    else
                    {
                        // 打字机：按 Reveal 裁剪当前段可见字符数
                        int vis = pe->reveal - sg.offset;
                        if (vis <= 0)
                        {
                            x += sg.width;
                            continue;
                        }
                        if (vis > sg.len)
                            vis = sg.len;
                        TextOutW(mem, x, y, sg.p, vis);
                    }
                    x += sg.width;
                }
            }

            SelectObject(mem, oldFont);
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);

            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hWnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT;   // 不挡鼠标，交给下面的地编
        default:
            break;
        }
        return DefWindowProcA(hWnd, msg, wParam, lParam);
    }

    void EnsureClass()
    {
        if (s_classRegistered)
            return;
        WNDCLASSA wc{};
        wc.lpfnWndProc = EntryProc;
        wc.hInstance = static_cast<HINSTANCE>(FA2sp::hInstance);
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = "FA2spTextPreview";
        RegisterClassA(&wc);
        s_classRegistered = true;
    }

    void StopTickIfIdle()
    {
        if (!s_entries.empty())
            return;
        if (s_tickWnd && IsWindow(s_tickWnd))
        {
            KillTimer(s_tickWnd, kTimerId);
            DestroyWindow(s_tickWnd);
        }
        s_tickWnd = nullptr;
    }

    void TickEntries()
    {
        const int anchorY = s_anchorY;

        for (auto it = s_entries.begin(); it != s_entries.end();)
        {
            DemoEntry& e = *it;
            ++e.age;

            // 打字机（Random 走乱码揭示，不用 Reveal）
            if (e.comein != ComeinRandom)
            {
                if (++e.typeTimer >= s_cfg.TypeSpeed)
                {
                    e.typeTimer = 0;
                    if (e.reveal < static_cast<int>(e.text.size()))
                        ++e.reveal;
                }
            }

            if (e.leaving)
            {
                // 让位：下移一个行位 + 同步渐隐（COD 与非 COD 共用）
                e.fade -= 100 / s_cfg.UpDownOutFrames;
                if (e.comein == ComeinUpToDown)
                {
                    const int targetY = anchorY + s_cfg.UpDownLine;
                    const int dy = targetY - e.y;
                    if (dy > 0)
                    {
                        int step = dy / 3;
                        if (step == 0) step = 1;
                        e.y += step;
                    }
                }
                else
                {
                    e.leaveOffset += s_cfg.LeaveStep;
                }
            }
            else if (e.comein == ComeinUpToDown)
            {
                // 入场：从锚点上方落位（dy/3 指数逼近）+ 淡入
                const int dy = anchorY - e.y;
                if (dy > 0)
                {
                    int step = dy / 3;
                    if (step == 0) step = 1;
                    e.y += step;
                }
                if (e.fade < 100)
                {
                    e.fade += 100 / s_cfg.UpDownFadeIn;
                    if (e.fade > 100) e.fade = 100;
                }
            }
            else if (e.comein == ComeinFading)
            {
                if (e.age < s_cfg.FadeIn)
                    e.fade = static_cast<int>(SmoothStep(
                        static_cast<float>(e.age) / s_cfg.FadeIn) * 100.0f + 0.5f);
                else if (e.age > e.maxTtl - s_cfg.FadeOut)
                    e.fade = static_cast<int>(SmoothStep(
                        static_cast<float>(e.maxTtl - e.age) / s_cfg.FadeOut) * 100.0f + 0.5f);
                else
                    e.fade = 100;
            }

            if (e.fade < 0) e.fade = 0;
            if (e.fade > 100) e.fade = 100;

            // 生命结束：让位渐隐淡尽，或普通 TTL 归零
            bool dead = false;
            if (e.leaving)
                dead = (e.fade <= 0);
            else if (--e.ttl <= 0)
                dead = true;

            if (dead)
            {
                if (e.hwnd && IsWindow(e.hwnd))
                    DestroyWindow(e.hwnd);
                it = s_entries.erase(it);   // erase 返回下一个，e 之后不再使用
                continue;
            }

            if (e.hwnd && IsWindow(e.hwnd))
            {
                int drawY = e.y;
                if (e.leaving && e.comein != ComeinUpToDown)
                    drawY += e.leaveOffset;

                SetWindowPos(e.hwnd, HWND_TOPMOST, s_anchorX, drawY, 0, 0,
                    SWP_NOSIZE | SWP_NOACTIVATE);
                SetLayeredWindowAttributes(e.hwnd, 0,
                    static_cast<BYTE>(e.fade * 255 / 100), LWA_ALPHA);
                InvalidateRect(e.hwnd, nullptr, FALSE);
            }
            ++it;
        }

        StopTickIfIdle();
    }

    LRESULT CALLBACK TickProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_TIMER && wParam == kTimerId)
        {
            TickEntries();
            return 0;
        }
        return DefWindowProcA(hWnd, msg, wParam, lParam);
    }

    void EnsureTickWindow()
    {
        if (s_tickWnd && IsWindow(s_tickWnd))
            return;

        static bool clsReg = false;
        if (!clsReg)
        {
            WNDCLASSA wc{};
            wc.lpfnWndProc = TickProc;
            wc.hInstance = static_cast<HINSTANCE>(FA2sp::hInstance);
            wc.lpszClassName = "FA2spTextPreviewTick";
            RegisterClassA(&wc);
            clsReg = true;
        }

        s_tickWnd = CreateWindowExA(0, "FA2spTextPreviewTick", "", 0,
            0, 0, 0, 0, HWND_MESSAGE, nullptr,
            static_cast<HINSTANCE>(FA2sp::hInstance), nullptr);
        if (s_tickWnd)
            SetTimer(s_tickWnd, kTimerId, kTickMs, nullptr);
    }

    /// <summary>屏幕工作区中央，返回窗口左上角目标坐标。</summary>
    void ComputeAnchor(int winW, int winH)
    {
        RECT wa{};
        if (!SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0))
        {
            wa.left = wa.top = 0;
            wa.right = GetSystemMetrics(SM_CXSCREEN);
            wa.bottom = GetSystemMetrics(SM_CYSCREEN);
        }
        s_anchorX = wa.left + (wa.right - wa.left - winW) / 2;
        s_anchorY = wa.top + (wa.bottom - wa.top - winH) / 2;
    }
} // namespace

void Stop()
{
    for (auto it = s_entries.begin(); it != s_entries.end(); ++it)
        if (it->hwnd && IsWindow(it->hwnd))
            DestroyWindow(it->hwnd);
    s_entries.clear();

    if (s_tickWnd && IsWindow(s_tickWnd))
    {
        KillTimer(s_tickWnd, kTimerId);
        DestroyWindow(s_tickWnd);
    }
    s_tickWnd = nullptr;
    s_effect = 0;
    s_bracket = 0;
}

void PlayDemo(int effectIndex, int bracketKind)
{
    LoadConfig();
    EnsureFont();
    EnsureClass();

    // 同一时刻只保留一条演示：点新的就先把旧的清掉（UpToDown 的让位在
    // 单条演示里没有意义，否则每点一次都残留一堆字幕）
    Stop();

    s_effect = effectIndex;
    s_bracket = bracketKind;

    // 效果：0 / 未注册 → 纯白、不套效果，仅全局出场生效（与 DLL 一致）
    EffectDef eff;
    int comein = s_globalComein;
    if (effectIndex >= 1)
    {
        auto it = s_effects.find(effectIndex);
        if (it != s_effects.end())
        {
            eff = it->second;
            if (eff.comein != ComeinNone)
                comein = eff.comein;   // 效果自带出场优先于全局
        }
    }

    // 演示文本会按被点的括号位包起来，所以"括号内着色"能被真实看到。
    // 文本本身随 FA2 的语言设置走（FinalAlert.ini [FinalSun] LanguageSP）：
    // 中文界面显示「演示文字」，其它语言显示 "Demo Text"，中文界面里不会再
    // 蹦出一串英文。
    const wchar_t* demoText = ExtraWindow::IsChineseUI()
        ? L"\u6F14\u793A\u6587\u5B57"
        : L"Demo Text";

    std::wstring wtext;
    switch (bracketKind)
    {
    case 1:  wtext = std::wstring(L"(") + demoText + L")"; break;
    case 2:  wtext = std::wstring(L"[") + demoText + L"]"; break;
    case 3:  wtext = std::wstring(L"<") + demoText + L">"; break;
    default: wtext = demoText; break;
    }

    s_entries.emplace_back();
    DemoEntry& e = s_entries.back();
    e.text = wtext;
    e.comein = comein;
    e.color = eff.color;
    e.blink = eff.blink;
    memcpy(e.pal, eff.pal, sizeof(e.pal));

    e.maxTtl = (s_cfg.TTL > 0) ? s_cfg.TTL : kDemoTtl;
    e.ttl = e.maxTtl;
    e.reveal = (comein == ComeinRandom) ? static_cast<int>(wtext.size()) : 0;
    e.seed = static_cast<unsigned>(GetTickCount()) * 2654435761u + static_cast<unsigned>(effectIndex) * 97u;

    BuildSegments(e);
    LayoutEntry(e);
    ComputeAnchor(e.winW, e.winH);

    // 入场初始状态
    if (comein == ComeinUpToDown)
    {
        e.y = s_anchorY - s_cfg.UpDownDrop;
        e.fade = 0;
    }
    else if (comein == ComeinFading)
    {
        e.y = s_anchorY;
        e.fade = 0;
    }
    else
    {
        e.y = s_anchorY;
        e.fade = 100;
    }

    e.hwnd = CreateWindowExA(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOPMOST,
        "FA2spTextPreview", "",
        WS_POPUP | WS_VISIBLE,
        s_anchorX, e.y, e.winW, e.winH,
        nullptr, nullptr, static_cast<HINSTANCE>(FA2sp::hInstance), nullptr);

    if (!e.hwnd)
    {
        s_entries.clear();
        return;
    }

    SetWindowLongPtrA(e.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&e));
    SetLayeredWindowAttributes(e.hwnd, 0, static_cast<BYTE>(e.fade * 255 / 100), LWA_ALPHA);
    InvalidateRect(e.hwnd, nullptr, TRUE);

    EnsureTickWindow();
}

bool IsSame(int effectIndex, int bracketKind)
{
    return !s_entries.empty() && s_effect == effectIndex && s_bracket == bracketKind;
}

bool IsPlaying()
{
    return !s_entries.empty();
}

} // namespace TextPreview
