#pragma once

// 演示字幕：触发器动作 526（彩色字幕）P3/P4/P5 三个效果参数旁的箭头按钮。
//
// 点击后在屏幕工作区中央弹出独立浮层，显示"演示文字"，并按 FallingStars.dll
// 的 FS::ColoredSubtitle 同一套配置与算法播放动画（改 DLL 那边时要同步这里）。
//
// 配置来源（与 DLL 完全一致，两种写法都认）：
//
//   [TextEffects]                  ; 旧写法：注册表 + 每个效果名一段
//     1=RedCOD        ; 说明       ; 行内注释会被剥掉（DLL 的 CleanToken）
//   [RedCOD]
//     TextColourRGB=230,40,40
//     TextBlinking=no
//     TextComein=UpToDown
//
//   [文本效果] / [TextEffectDefs]  ; 新写法：单节内联 + 动画参数
//     TextComein=UpToDown
//     BlinkPeriod=24
//     1=RedCOD,230,40,40,no,UpToDown
//
// 演示文本会按被点的括号位包裹，例如点 P3 显示「(演示文字)」，因此能看到
// "只有括号内被着色、括号本身不绘制"的真实效果。
namespace TextPreview
{
    /// <summary>播放一次演示字幕（会先清掉上一次的）。
    /// effectIndex = 效果序号（0 = 不染色，仅全局 TextComein 生效）；
    /// bracketKind = 触发它的控件序号（1 = ()，2 = []，3 = &lt;&gt;）。</summary>
    void PlayDemo(int effectIndex, int bracketKind);

    /// <summary>立即关闭全部演示窗口。</summary>
    void Stop();

    /// <summary>当前演示是否就是这组参数（用于"再点一次停止"）。</summary>
    bool IsSame(int effectIndex, int bracketKind);

    /// <summary>演示窗口是否还在屏幕上。</summary>
    bool IsPlaying();
}
