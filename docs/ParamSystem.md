# FA2 触发参数体系：源码级拆解

> 对象：FA2sp-HE 1.5.3 源码 + 地编数据 `Map Editor\FAData*.ini`
> 所有行号均指本仓库源码当前状态，可逐条核对。

---

## 0. 一句话模型

一个动作/事件的参数位，本质是**两次跳转 + 一次字符串拼接**：

```
动作行第 i 段（一个整数 Pn）
   │  ①查 [Chinese-ParamTypes] 的键 Pn
   ▼
(显示名, loader)
   │  ②把 loader 交给 LoadParams()
   ▼
loader <500 → 硬编码 case 分支（1=路径点, 2=动作列表, 10=CSF…）
loader ≥500 → 查 [NewParamTypes] 的键 loader → 决定从哪个 INI 的哪个段取值
   │  ③按 UseValue / StrictOrder 拼出 "键 - 值" 或 "值"
   ▼
下拉框条目；选中后 TrimStringIndex 截断回左边的值存进地图
```

**三层数据结构**，缺一层就静默失败（不报错、不崩溃，只给你一个空下拉框）：

| 层 | 位置 | 键 | 值 |
|---|---|---|---|
| L1 动作行 | `[Chinese-ActionsRA2]` / `[English-ActionsRA2]` | 动作号 | 14 段 CSV |
| L2 参数类型 | `[Chinese-ParamTypes]` / `[English-ParamTypes]` | L1 里的那 7 个整数 | `显示名,loader` |
| L3 数据源 | `[NewParamTypes]`（不分语言）+ 具体段（`[Chinese-Boolean]` 等） | loader | `段名,LoadFrom,StrictOrder,ShowUIName,UseValue` |

---

## 1. L1：动作行的 14 段

`CNewTrigger.cpp:3542`

```cpp
auto actionInfos = FString::SplitString(fadata.GetString(
    ExtraWindow::GetTranslatedSectionName("ActionsRA2"),
    thisAction.ActionNum,
    "MISSING,0,0,0,0,0,0,0,0,0,MISSING,0,1,0"), 13);
```

`SplitString(s, 13)` = 最多切 13 刀 → **必须 14 段**，不足由 `FString.cpp:29-35` 自动补空串（不越界）。

| 下标 | 含义 | 源码 |
|---|---|---|
| 0 | 下拉里显示的动作名 | `3553` `GetActionDisplayName` |
| 1–7 | **P1–P7**，各是一个整数 | `3555-3557` `paramType[i]=actionInfos[i+1]` |
| 8,9 | 保留（全文件恒 0） | — |
| 10 | 描述，`%1`→`,` `%2`→`;` | `3544` + `FString.cpp:185-197` |
| 11 | 保留 | — |
| 12 | 标志（YR 新增动作多为 0） | — |
| 13 | 动作号冗余副本 | — |

**P1–P7 那个整数的三种状态**（`3577-3612`）：

```cpp
if (paramIdx[i] > 0)   → 显示第 usageIdx 个控件，控件类型交给 loader 决定
else                   → 不显示；thisAction.Params[i] = |paramIdx[i]|（固定值）
```

- **正数** = L2 的键
- **负数** = 该位不占控件，游戏里恒等于 `|n|`（例：`22` 号 P1=`-2`，永远填 2）
- **0** = 该位彻底不用

> 控件只有 6 个（`ACTION_PARAM_COUNT 6`，`CNewTrigger.h:17`），所以 7 个参数位里最多 6 个可见。右侧参数框的**序号**是"可见顺序"，不是 Pn 的下标，中间空位会被压缩。

### 事件行是另一套：9 段

`CNewTrigger.cpp:3385`

```cpp
auto eventInfos = FString::SplitString(fadata.GetString(
    ExtraWindow::GetTranslatedSectionName("EventsRA2"),
    thisEvent.EventNum, "MISSING,0,0,0,0,MISSING,0,1,0"), 8);   // 8 刀 → 9 段
paramType[0] = eventInfos[1];   // P1
paramType[1] = eventInfos[2];   // P2
// P3 在 eventInfos[3]，只有 P1 的 code=="2" 时才启用
```

| 下标 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| 含义 | 名称 | P1 | P2 | P3 | 保留 | 描述 | 0 | 1 | 事件号 |

事件只有 **2 个可见控件**（P3 借用同一个），而且 P3 是否出现由 **P1 解析后的值**决定（`3417`）：

```cpp
if (thisEvent.Params[0] == "2") {   // 即 ParamTypes 第二段 code
    thisEvent.P3Enabled = true;
    EventParamsUsage[usageIdx++] = std::make_pair(true, 1);   // P2
    EventParamsUsage[usageIdx++] = std::make_pair(true, 2);   // P3
}
```

这就是"参数代码（code）"机制：`ParamTypes` 的**第三段**。`code="2"` 表示"这个事件带 3 个参数"，否则只有 2 个。写错 code 的结果是 P3 输入框根本不出现。

---

## 2. L2：ParamTypes —— 唯一容错薄弱点

`CNewTrigger.cpp:3559-3565`

```cpp
pParamTypes[i] = FString::SplitString(fadata.GetString(
    ExtraWindow::GetTranslatedSectionName("ParamTypes"), paramType[i], "MISSING,0"));
paramIdx[i] = atoi(paramType[i]);
```

- 键 = L1 里的整数（原样字符串查，"110" 就是 "110"）
- 值 = `显示名,loader[,code]`；`[0]` 拿去当参数框上方的标签（`3629`），`[1]` 拿去 `LoadParams`（`3626-3627`），`[2]` 只对事件有意义（见上节的 code）
- **查不到就是 `MISSING,0`** → 标签显示 `MISSING`、loader=`0` → `LoadParams` 的 switch 没有 case 0 → **一个条目都不加** → 下拉框空白，编辑框只剩地图里存的原始数字。

这就是"下拉框什么都没有"的唯一成因类别：**不是名字没对上，是列表根本没内容**。

三条铁律：

1. 段名带语言前缀：`GetTranslatedSectionName`（`Common.cpp:170-176`）= `Language + "-" + 段名`，该段不存在才回落原名。所以 `[English-ParamTypes]` 和 `[Chinese-ParamTypes]` 必须**键一致**——缺一个键，切到那门语言就 `MISSING`。
2. loader 是**数字字符串**。`LoadParams` 里是 `switch(atoi(idx))`，写 `rules`、`fadata` 这种字面量一律 `atoi=0` → 空框。
3. 值里带 `;` 注释是安全的（`INI` 语法），但**别在显示名里写逗号**——`显示名,loader` 按逗号切。

---

## 3. L3：NewParamTypes 的 5 个字段

`Common.cpp:370-380`

```cpp
auto atoms3 = FString::SplitString(fadata.GetString("NewParamTypes", idx), 4);
auto sectionName = atoms3[0];   // 段名
auto& loadFrom   = atoms3[1];   // 数据源编号
auto& strictOrder= atoms3[2];   // 是否按序号顺序
auto& showUIName = atoms3[3];   // 是否追加 UIName
auto& useValue   = atoms3[4];   // 存值 / 存键
```

`LoadFrom` 编号表（`Common.cpp:1528-1560`，可用数字或英文）：

| 值 | 含义 | 别名 |
|---|---|---|
| 0 | FAData（本套 ini） | `fadata` |
| 1 | rules | `rules` |
| 2 | rules + 地图 | `rules+map` |
| 3 | 当前地图 | `map` |
| 4 | art | `art` |
| 5 | sound | `sound` |
| 6 | theme | `theme` |
| 7 | ai + 地图 | `ai+map` |
| 8 | eva | `eva` |
| 9 | 当前地形 | `theater` |
| 10 | ai | `ai` |

之后的渲染有四条互斥分支（`Common.cpp:384-491`）：

### 分支 A：`UseValue=1` —— 显示"值"，存"值"

`403-425`：遍历段里的 `(键,值)`，输出 `值`，可选追加 ` - UIName`。
适用：段的键是内部编号、值是给人看的名字（`528=DialogList,8,0,0,1`——EVA 语音列表存的是语音文件名）。

### 分支 B：`StrictOrder=1` —— 显示"序号 - 值"，存"序号"

`428-460`：`ParseIndicies(section, true)` 把段按编号收集成数组，输出 `i - 值`（用**循环下标** i，不用原键）。
适用：键必须从 0 连续（`554/558/559` 等改属性类）。

### 分支 C：其余 —— 显示"键 - 值"，存"键"

`461-487`：`GetUnorderedUnionSection` 取合并后的 map，输出 `键 - 值`。
`MultimapHelper.cpp:272-290` 会把**键或值为空**的条目直接跳过——又一条"空框"成因。
适用：枚举型（`518=Boolean`、`565=RadarMode`、`568=TextEffects`）。**键就是存进地图的数字**，所以键必须写成 1,2,3…（或 -1,0,1…）。

### 分支 D：两个硬拦截

| 拦截 | 条件 | 去处 |
|---|---|---|
| `TextEffects` | `LoadFrom` ∈ {1,rules} | `LoadParam_TextEffects` 读 rules 的 `[TextEffects]` |
| `PageIndex` | 无条件 | `LoadParam_PageIndex` 复刻 `Misc/Panel.cpp` 的注册顺序 |

### `loader < 500` 的硬编码区

`Common.cpp:289-366`，只有 `0..20` 这些 case：

| loader | 内容 | | loader | 内容 |
|---|---|---|---|---|
| 1 | 路径点 | | 11 | 标签 |
| 2 | 动作列表 | | 12 | 浮点（`ActionParamUsesFloat`） |
| 3/4/5 | 所属方（含 -1/-2/-3 附加项） | | 13 | 所属方 + 全部 |
| 6/7 | 所属方（Ares 多点） | | 14 | 所属方 + 强制敌我 |
| 8 | 科技类型 | | 15 | 小队 |
| 9 | 触发 | | 16–20 | 飞机/步兵/车辆/建筑/关卡 |
| 10 | CSF 文本 | | | |

**21–499 是死区**：switch 落空 → 静默空框。所以自建 loader 只有两条路：写进 C++ 加 case，或者用 `≥500` 走数据驱动。

---

## 4. 存值链路（容易被忽略的一半）

```cpp
// CNewTrigger.cpp:2590-2626
FString text = vcbActionParameter[index].GetSelectedText(edited);
ExtraWindow::TrimStringIndex(text);        // Common.cpp:1562：截到第一个 " - "
text.Replace(",", "");                     // 逗号会被 INI 吃掉，直接删
CurrentTrigger->Actions[..].Params[..] = text;
```

`TrimStringIndex` 只认 **`" - "`（空格-短横-空格）**。所以：

- 显示 `1 - RedCOD - 红色字幕` → 存 `1` ✅
- 显示 `1-RedCOD` → 截不断，存 `1-RedCOD` ❌（游戏读不到数字）
- `UseValue=1` 且值里本身含 ` - ` → 会被截断 ❌

回显方向（`2333-2361`）：拿存的值 `v` 去 `FindStringExactStart(v + " ")`，找不到再 `CB_FINDSTRINGEXACT` 精确匹配；都失败就只留编辑框里的裸值。**"看起来只有一个数字"= 列表里没有以 `v + 空格` 开头的条目**。

---

## 5. 第二套判定：GetParamType

`Common.cpp:1798-1896` 是**独立实现**，只决定控件的**行为**（点箭头按钮干什么、CSF 走不走编辑器），不影响列表内容。

| 返回 | 触发条件 |
|---|---|
| `CSF` | `paramIdx=="10"` |
| `Waypoint` | `"1"` |
| `Trigger` | `"9"` / `(Triggers|Actions|Events) && loadFrom∈{map}` |
| `Team` | `"15"` / `TeamTypes && loadFrom∈{map,ai}` |
| `Tag` | `"11"` / `Tags && map` |
| `TextEffect` | `TextEffects && loadFrom∈{0,fadata,1,rules,2,rules+map,map}` |
| `PageIndex` | `PageIndex`（无条件） |
| `None` | 其余 |

**坑**：这里和 `LoadParams` 是两个函数、两套判据。历史上 `TextEffects` 在 `LoadParams` 里接受 `0`、在 `GetParamType` 里不接受 → 列表能出来、但点箭头没反应。本次已统一（`Common.cpp:1879` 加 `0/fadata`）。

---

## 6. 排序

`INISectionEntriesComparator`（`FA2pp/CINI.h:15-24`）先比长度再比字典序 → `1,2,…,9,10` 自然序，不是 `1,10,2`。数字键和负键（`-1`）混排时按长度优先，`-1` 会排在 `0` 前面（长度 2 > 1）。

---

## 7. 新增一个"读注册表的下拉"的标准配方

以文本效果为例（已落地）：

```ini
; ① 动作行用 L2 的键（不是 L3 的键！）
526=彩色字幕 (FallingStars),0,13,110,110,110,0,0,0,0,描述…,0,1,526

; ② L2：键 110，显示名 + loader=568
[Chinese-ParamTypes]
110=文本效果,568
[English-ParamTypes]
110=Text effect,568

; ③ L3：段名 + LoadFrom=0(FAData) + StrictOrder=0 + ShowUIName=1 + UseValue=0
[NewParamTypes]
568=TextEffects,0,0,1,0

; ④ 真正的条目：键=存进地图的数字
[Chinese-TextEffects]
1=RedCOD - 红色字幕
2=Brown - 棕色字幕
[English-TextEffects]
1=RedCOD
2=Brown
```

四条自检：

1. 动作行填的是 **110**（L2 键），填 **568** → `MISSING,0` → 空框。
2. `[Chinese-TextEffects]` 必须在**已 Include 的 ini** 里，且段名带语言前缀。
3. 键必须是能存的数字，值里不要有半角逗号。
4. 改完 ini 必须**完全退出地编**——FAData 只在启动时读一次。

第五条（本次踩到）：**`GetParamType` 也要认这个段名**，否则列表出得来、但点箭头没反应。它和 `LoadParams` 是两套判据，改一处必须同时看另一处。

---

## 8. 一次全量扫描的结果

`tools/validate_fadata_params.py` 按上面所有规则逐条复算（动作 14 段 / 事件 9 段 / loader 分区 / LoadFrom），当前数据（MO + FallingStars）：

| 项 | 结果 |
|---|---|
| 中/英 ParamTypes 键 | 各 121 个，完全一致 ✅ |
| loader 指向不存在的 NewParamTypes | 0 ✅ |
| **引用不存在 ParamTypes 键的参数位** | **72 处** ❌ |
| 动作 526 全链路 | 14 段 / P2=13→CSF / P3-P5=110→568→`[Chinese-TextEffects]` 7 条 ✅ |

72 处的分布非常集中：全部是 **Phobos 移植动作 549–652**，它们引用了 `150–185` 这批 ParamTypes 键，而本套 FAData 从 `118` 之后就没有再定义。按出现次数：

```
150×12  185×6  162×6  161×4  178×4  157/158/159×3  183×2  164×2
其余 151~184 各 1 次
```

含义：这些动作的对应参数位在界面里**一定是空下拉**（只显示裸数字）。这不是新增功能造成的，是这批动作搬过来时没带 ParamTypes 定义。

另外 `44 = 阵雨,0    ;26` 这一条把 loader 写进了注释区，`atoi` 拿到 0，58 号动作的 P2 也是空框。

---

## 9. 已知实现债

1. `LoadParams` 与 `GetParamType` 判据重复且不同源（本次已对齐 TextEffects，其余仍需留意）。
2. loader `21–499` 静默死区，没有断言/日志。
3. `MISSING,0` 回落不打印任何提示，排查全靠人肉。
4. `FAData_Customized.ini` 已挂在 `FAData.ini` 的 `[Include]` 第 7 位，但文件不存在——**自定义内容应放这里**，不必再改 200KB 的 `FAData_TriggerAndScript.ini`。

---

## 10. 关于"还是 1"

列表为空 → `VirtualComboBoxEx` 的 `items` 为空 → 下拉展开无条目 → 编辑框显示 `Params[i]` 的裸值 `1`。所以看到"1"只说明一件事：**那一刻 `GetUnorderedUnionSection("Chinese-TextEffects")` 返回了空**。

### 实际结论（19:52 证实）

前几轮一直改的是 `Mental Omega - TAW\Map Editor`，而**真正在跑的是另一份安装**：

```
FA2SP_HDM_Edition_1.5.1_MentalOmega\FA2SP_HDM_Edition_1.5.1_MentalOmega
```

判据（不是推测）：

| 证据 | 游戏目录 Map Editor | HDM 目录 |
|---|---|---|
| `FA2sp.log` 时间 | 11-29 02:35，1.2 KB | **12-05 19:47，1.6 MB** |
| 日志首行 | 旧 | `FA2sp Logger Initializing at 2026/12/05 19:45:14` |
| 526 动作行 | `0,13,110,110,110` | `0,13,6,2,6` ← 界面显示 文本/数值/所属方/数值/数值 |
| ParamTypes 最大键 | 118 | 109（无 110–118） |
| NewParamTypes | 500–576 | 500–567 |

也就是说：数据改动全部落在了一个没被启动的目录。地编标题栏显示的是 `[TS] Exe=` 指定的**游戏路径**，不是地编自己的安装路径，所以光看标题栏会误判。

**教训**：改地编数据前，先看 `FA2sp.log` 的 mtime 和首行启动时间，那才是"当前实例在哪"的唯一硬证据。

---

## 11. 本轮改动与状态

| 改动 | 位置 | 状态 |
|---|---|---|
| `GetParamType` 接受 `0/fadata` 来源的 `TextEffects` | `Common.cpp:1879` | 已编译，0 error，已部署 |
| 校验脚本 | `tools/validate_fadata_params.py` | 可运行，输出见 §8 |
| 本文档 | `docs/ParamSystem.md` | — |

部署：`Map Editor\FA2sp.dll` = 编译产物，MD5 `f3e3125b…`（12,326,400 B），备份 `FA2sp.dll.bak-20261205-2202`；旧文件在被占用时先 `mv` 成 `FA2sp.dll.old-running` 再覆盖，重启 FA2 才生效。

**未实测**：界面下拉是否已显示 7 条、箭头预览是否正常。数据链已用脚本逐层复算通过，但 FA2 只在启动时读 FAData，必须完全退出重开才作数。

---

## 12. 演示字幕（TextPreview / PlayDemo）

动作 526 的 P3/P4/P5 右侧箭头不再是"预览真实字幕文本"，而是**演示字幕**。
实现以 `FallingStars-main/src/Misc/ColoredSubtitle.cpp` 为唯一依据 —— 同一份配置、
同一套算法，那边改规则这里必须同步。

### 12.1 配置来源（两种写法都认）

```ini
[TextEffects]              ; 旧写法：注册表 + 每个效果名一段
1=RedCOD        ; 说明     ; ← 行内注释会被剥掉
[RedCOD]
TextColourRGB=230,40,40
TextBlinking=no
TextComein=UpToDown

[文本效果]                 ; 新写法：单节内联 + 动画参数（TextEffectDefs 等价）
TextComein=UpToDown
BlinkPeriod=24
DecodeFrames=30
TTL=300
1=RedCOD,230,40,40,no,UpToDown
```

节名尝试顺序：`TextEffectDefs` → `文本效果`(GBK) → `文本效果`(UTF-8)。
中文名两种存档编码都试，所以 ANSI 和 UTF-8 的 rules 都能命中；
**建议优先 ASCII 别名**，不受编码影响。

### 12.2 必须清洗行内注释

`CINI::GetString` / `CCINIClass::ReadString` 都**不**剥行内 `;` 注释。
现网 rules 写成：

```ini
1=RedCOD        ; 红色 COD 式字幕（红 + 下移轮播）
```

整串（含注释）会被当成效果名，再去找 `[RedCOD        ; 红色...]` 必然找不到，
颜色 / 闪烁 / 出场全部落回默认 → **演示永远是白字、无动画**。
这就是"演示没效果"的根因。本版在读值后统一 `CleanToken`（截到 `;`、去首尾空白），
DLL 侧同样处理，两边一致。

### 12.3 与 DLL 对齐的算法

| 项 | 实现 |
|---|---|
| 窗口 | 每条字幕一个 `WS_POPUP` 分层窗口（`LAYERED \| TOOLWINDOW \| NOACTIVATE \| TRANSPARENT \| TOPMOST`），`WM_NCHITTEST` 返回 `HTTRANSPARENT`，不抢焦点、不挡操作 |
| 位置 | 屏幕工作区正中（`SPI_GETWORKAREA`）；DLL 是左侧/底部五分之一，地编按需求改居中 |
| 文本 | 中文界面 `演示文字`、英文/其它语言 `Demo Text`（见 §13），按被点的括号位包裹（P3 → `(演示文字)`、P4 → `[演示文字]`、P5 → `<演示文字>`），**括号不绘制**，从而真实呈现"只有括号内被着色" |
| 节奏 | 隐藏 message-only 窗口 + `WM_TIMER` 16ms，与游戏 60fps 对齐 |
| 分段 | 与 DLL 的 `BuildSegments` 同构：`()`/`[]`/`<>` 三段各自颜色，未括起固定纯白 |
| 闪烁 | `TextBlinking=yes` → 由基准色做 HSV 色相均布 7 色 + 相邻插值循环；灰阶基准回退彩虹 7 色 |
| None | 打字机 1 字/帧（`TypeSpeed` 可配） |
| Fading | 前 `FadeIn` 帧 `SmoothStep` 淡入、末 `FadeOut` 帧淡出 |
| UpToDown | 自锚点上方 `UpDownDrop` px 处 `dy/3` 逼近落位 + `UpDownFadeIn` 帧淡入；新字幕进场时把在场字幕标记让位（下移 `UpDownLine`，`UpDownOutFrames` 帧内渐隐） |
| Random | 30 帧（`DecodeFrames`）从左到右依次解码，半宽 ASCII / 全宽汉字两套故障池按字宽分流，空白保持 |
| TTL | 配了 `[文本效果].TTL` 就用它；未配用 180 帧（3 秒）。DLL 走 `RulesClass+0x14C0`，地编取不到 |

### 12.4 与 DLL 的已知差异

- **位置**：地编无游戏视口，锚点固定屏幕中央（需求要求）。
- **TTL**：见上，默认 180 而非 `MessageDuration×900`。
- **音效**：地编无 `VocClass` 上下文，不播提示音与打字音。
- **让位轮播**：代码支持（`leaving` 分支完整保留），但每次点击会先清掉上一条，
  所以单次演示看不到"被顶下去"的过程；这是为了避免地编里残留一堆浮动窗口。

### 12.5 自检

数据侧不用进游戏就能验：

```bash
python tools/validate_text_effects.py <rules文件> --selftest
python tools/validate_text_effects.py "<游戏目录>/rulesmo.ini"
```

脚本按与 DLL 完全相同的规则复算：效果表（颜色/闪烁/出场/来源）、动画参数、
行内注释清洗、越界夹取。12 条边界用例应全 PASS。

当前 `rulesmo.ini` 修复后应解析为：

| 序号 | 效果 | RGB | 出场 |
|---|---|---|---|
| 1 | RedCOD | 230,40,40 | UpToDown |
| 2 | Brown | 165,110,50 | None |
| 3 | Purple | 180,90,210 | None |
| 4 | PureCOD | 255,255,255 | UpToDown |
| 5 | PureRandom | 255,255,255 | Random |
| 6 | PureRed | 230,40,40 | None |
| 7 | Orange | 255,165,0 | None |

修复前 1–6 号全部是 `255,255,255 / no / None`（注释污染导致读不到效果段）。

源码：`FA2sp/ExtraWindow/TextPreview.{h,cpp}`；调用点 `CNewTrigger.cpp:4246`
（`OnClickParamJump` 的 `ParamType::TextEffect` 分支）。

---

## 13. 界面语言跟随 FA2 设置

编辑器自己的语言存在 `FinalAlert.ini [FinalSun] LanguageSP`（选项→语言 写进去的值，
也就是 `FALanguage.ini [Languages]` 的 value：中文包为 `Chinese`，英文包为 `English`），
运行时读进 `FinalAlertConfig::Language`。自绘窗口不再写死英文，而是**每次打开时**
按这个值切换，改完语言不用重启、也不用第二份 ini。

| 位置 | 实现 | 说明 |
|---|---|---|
| `ExtraWindow::IsChineseUI()` | `ExtraWindow/Common.cpp` | 每次调用都重读 `FinalAlertConfig::Language`（有意不缓存），Options 里切完语言立刻生效；匹配 `chinese` 前缀，兼容 `ChineseSP` 等变体，另接受 GBK 的「简体」 |
| `ExtraWindow::TrAnsi(en, zh)` | `ExtraWindow/Common.cpp` | 中文界面取 `zh`（宽字符 → `CP_ACP`），否则取 `en`，保证两条分支都来自同一张表 |
| 事件逻辑对话框 350 | `CNewTrigger/CTriggerLogicDlg.cpp` | 标题、顶部提示、「表达式：」、「全部为「与」」、确定/取消、行间的 与/或 按钮、帮助正文、替换确认、无事件提示，全部双语 |
| 「Logic:」标签 2014 | `CNewTrigger/CNewTrigger.cpp` `Initialize()` | 语言包里没有 `TriggerEventLogic` 键时回落到内置表，中文界面显示「逻辑：」 |
| 演示字幕文本 | `TextPreview.cpp` `PlayDemo()` | 中文界面「演示文字」，其它语言 `Demo Text`，仍按被点的括号位包裹 |

### 13.1 为什么中文串写成 `\u` 转义

`CTriggerLogicDlg.cpp` 与 `CNewTrigger.cpp` 原本是纯 ASCII，靠 `/source-charset:gbk`
编译。直接塞裸中文时，GBK 尾字节可能吞掉下一行（之前 `const int effectIndex` 被并入
注释、报 C2065 就是这么来的）。`\uXXXX` 在源码里是纯 ASCII，编译期直接生成 UTF-16，
再由 `WideCharToMultiByte(CP_ACP)` 落到 ANSI 控件上——不依赖源文件编码，也不怕尾字节
撞上 `0x5C`。

`TextPreview.cpp` 本身是 GBK 源文件（有中文注释），但演示文本同样用 `\u` 转义串，
理由一样。

### 13.2 回落顺序

1. 语言包有对应 key（`Translations::GetTranslationItem`，例如 `OK` / `Cancel`）→ 用语言包；
2. 没有 key → 用内置表（`IsChineseUI()` 决定中/英）；
3. 以上都没有 → 英文。

所以旧语言包最差也就是英文，不会出现「一半中文一半英文」或空白控件。

### 13.3 验证

```text
1) 选项 → 语言 = 简体中文，重开触发器编辑器：
   标题「事件逻辑」、「表达式：」、「全部为「与」」、按钮「与/或」、「确定/取消」；
   「?」弹出的帮助正文为中文；「Logic:」位置显示「逻辑：」。
2) 选项 → 语言 = English，同一对话框全部回英文，链路行为不变。
3) 动作 526 的 P3/P4/P5 箭头：中文界面浮层显示「(演示文字)」，
   英文界面显示「(Demo Text)」，颜色/闪烁/入场动画不变。
```

---

## 14. FAData 描述同步（按 FallingStars 源码，2026-12-12）

这次改的是**数据**，不是代码：`FAData_TriggerAndScript.ini` 里 11 个触发结果 + 18 个触发条件的
双语文案，全部按 `FallingStars-main/src` 重写/补齐。改完仍是 14 段（动作）/ 10 段（事件）格式，
`SplitString` 的字段位置一个没动，所以不影响任何已有地图。

### 14.1 覆盖清单（两个语言段都要有，缺一个就切语言变 MISSING）

| 类型 | 编号 | 源码依据 |
|---|---|---|
| 结果 | 520 / 521 | `Misc/UnitCounter.h`（P2 文本、P3 目标、P4 所属方、P5 种类/科技、归零锁存、让位） |
| 结果 | 526 | `Misc/ColoredSubtitle.h`（P3/P4/P5 = ()/[]/<> 效果序号、[TextEffects] 与 [文本效果] 双路径） |
| 结果 | 527 / 528 | `Ext/TAction/Body.h`（P2 槽名、P3 目标、P4 所属方、P5 种类、P6 科技、64 槽、可撤销开关） |
| 结果 | 530 | `Misc/CinematicBars.h`（P1 = 停留帧，负数=不停留，BackGroundDropTime/Width） |
| 结果 | 531 / 532 / 533 / 534 | `Misc/Panel.h`（P1 页面 idx 从 0 起、P2 面板 / 操作 / 状态） |
| 结果 | 536 | `Misc/Transitions.h`（P1 = 类型 1..8，TurnBackGroundTimeN 默认 180/60/120） |
| 条件 | 607 / 608 / 609 | `Misc/UnitCounter.h`（P1 种类、P2 = N，只统计触发所属方，纯判定不绘制） |
| 条件 | 620 ~ 634 | `Misc/EventConditions.h`（击杀/军衔/损失/耐久，三元组 等于/大于/小于） |

### 14.2 本轮实际改动

1. **英文事件段补 607/608/609**：`[English-EventsRA2]` 之前只有 Phobos 的 607/608/609 **动作**，
   事件侧缺失 → 英文界面选不到「单位数量 =/>/< N」。现已补在 606 之后。
2. **607/608/609 的 P1 从 `48`（裸数值）改成 `120`（单位种类）**：`120=单位种类,570,2`，
   `570=UnitCategory` 指向 `[English/Chinese-UnitCategory]` → 编辑时是 0全部/1载具/… 下拉，
   存进地图的仍是 0..5 整数。`code=2` 与原来一致，不会多出/少掉参数框。
3. **520/521/526/527/528/530/531/532/533/534/536 的中英文描述重写**：补上源码里后来才定稿的
   行为（计数归零锁存、字幕 `[文本效果]` 新节与动画键、状态槽 64 个、转场 7 号默认 180 帧等）。
4. **620 ~ 634 名字统一加 `(FallingStars)` 标记**：和 607/608/609 一致，下拉里一眼能认出是自研事件，
   不会和 Phobos 的 600 ~ 606 混在一起。
5. 顺手修掉一处会让描述被截断的逗号：`[English-EventsRA2] 623`（另一份地编副本里写成
   `...specified house, any category.`，逗号会被当字段分隔符）。

### 14.3 两个必须注意的坑（这次没动，属于既有问题）

- **描述里的 ASCII `,` 会被 `SplitString` 当字段分隔符**：要写逗号只能写 `%1`，分号写 `%2`。
  本轮新增文案全部避开裸逗号/分号。
- **`[Chinese-ParamTypes] 44=阵雨,0    ;26` 的行内注释没被剥**：FA2 的 `GetString` **不剥**行内
  `;`，所以 loader 变成 `0    ;26` → 非数字 → 空框。要修就把 `;26` 挪到独立行。
  同一原因，Phobos 移植来的 549 ~ 652 有 72 个参数位引用 `150 ~ 185` 这些**不存在的 ParamTypes 键**，
  那些框在界面上仍是空的（与本轮改动无关，属于待补的 Phobos 参数表）。

### 14.4 校验

```text
自写结构检查（两份文件，各 58 个条目）：
  动作 14 段 / 事件 10 段     全部通过
  描述字段内无 ASCII , 和 ;   全部通过
  中英键一一对应              缺失 0
tools/validate_fadata_params.py：
  ParamTypes 英文 124 / 中文 124，仅英文/仅中文 均无
  报错 72 处，全部落在 Phobos 动作 549~674 与事件 557~559（缺 150~185 键），
  FallingStars 的 520~536 / 607~634 命中 0 处
```

---

## 15. 启动框里的名称（2026-12-13 定稿）

「启动框」其实是**两个**地方，各自有各自的文本源，改名字必须两处一起改，只改一处会出现
「标题是新名字、版本行是旧名字」的错位：

| 位置 | 文本来源 | 现在显示 |
|---|---|---|
| 加载框标题 / 主窗口标题 | `FALanguage_*.ini` → `[Chinese-Strings] MainDialogCaption`（`MainDialogCaptionRA2` 同值） | `Final Alert 2 SP: HDM Edition 1.5.3 FSSEX` |
| 加载框 `Version:` 行 | DLL：`LOADING_VERSION` ← `__str(PROGRAM_TITLE)`，由 `DEFINE_HOOK(47FACE, CLoading_OnInitDialog_ProgramInfo)` 写进 `CSCVersion` | 同上 |
| 崩溃报告头 | `VERSION_STRVER` + `__str(HDM_PRODUCT_VERSION)` | `HDM Edition 1.5.3 FSSEX, HDM Edition` |

`FA2sp/FA2sp.Constants.h` 里的相关宏：

```cpp
#define HDM_PRODUCT_VERSION HDM Edition
#define PROGRAM_TITLE Final Alert 2 SP: HDM Edition 1.5.3 FSSEX
#define VERSION_STRVER "HDM Edition 1.5.3 FSSEX"
#define LOADING_VERSION __str(PROGRAM_TITLE)
```

这三个名字都沿用 HDM1.5.3 源码的写法（`Final Alert 2 SP: HDM Edition 1.5.x`），只在末尾
追加本分支标记 `FSSEX`。`PROGRAM_TITLE` 保持**裸 token**（不加引号），因为所有调用点都写成
`__str(PROGRAM_TITLE)`。

### 15.1 为什么语言包里要写死全名，而不用 `%9`

HDM1.5.3 源码里 `MainDialogCaption=%9`，`%9` 由**游戏自己的**字符串表替换成
`FinalAlert 2(tm)`（`FALanguage_*.ini` 第 3 行注释写得很清楚），不是由 `PROGRAM_TITLE` 替换；
`Translations::TranslateOrDefault` 里的 `%9` 替换只服务于 `CFinalSunDlg` 的批量导出路径。
所以标题栏里如果留着 `%9`，看到的是 `FinalAlert 2(tm)` 而不是我们想要的产品名。

结论：`MainDialogCaption` 直接写全名。DLL 侧的 `Version:` 行仍然走 `PROGRAM_TITLE`，
两边字符串保持一致。

### 15.2 编译期坑：FA2sp.cpp 的编码

`FA2sp.cpp` 一度被写成 UTF-8，而工程是 `/source-charset:gbk`。第 1628 行注释
（`...都要多点一次「确定」。`）在 GBK 视角下末尾多出一个孤立的首字节，把换行吃掉，
下一行 `bool bMutexResult = ...` 被并进注释 → `C2065: bMutexResult 未声明`。
已整文件转回 GBK（备份 `FA2sp/FA2sp.cpp.utf8-bak-20261212`），全仓现在只有它一个
UTF-8 源文件，其余 13 个含中文的源文件都是 GBK。

### 15.3 部署（2026-12-13）

| 目录 | 结果 |
|---|---|
| `FA2SP_HDM_Edition_1.5.1_MentalOmega\FA2sp.dll` | 12,326,400 B，MD5 `e9aa1657`，备份 `.bak-20261213-*` |
| `Mental Omega - TAW\Map Editor\FA2sp.dll` | 同上 |

语言包（`FALanguage_Chinese.ini` / `FALanguage_English.ini` 的 `MainDialogCaption` +
`MainDialogCaptionRA2`）在四处落地：上面两个安装目录，加 `FA2sp-HE_1.5.3/Supplementary`
的两份模板，保证重新打包也一致。

验证方式：

```text
二进制里 Final Alert 2 SP: HDM Edition 1.5.3 FSSEX  出现 7 次
旧串 HDM1.5.3 FSSEX                                  0 次
旧串 Final Alert 2 1.02 - FA2sp                      0 次
语言包 MainDialogCaption 六处全部为新名，%9 残留 0 处
```

界面实测需要重启地编（DLL 与语言包都只在启动时读一次）。
