# FA2sp — HDM Edition 1.5.3（低配渲染分支）

> 本仓库基于 [handama/FA2sp](https://github.com/handama/FA2sp) 的 `HE_1.5.3`（上游 commit `9fae21e`）二次开发，主要加入面向低显存/低内存机器的渲染优化，并附带本分支的若干编辑器改进。原版项目见 [secsome/FA2sp](https://github.com/secsome/FA2sp)。

## 本分支改了什么

### 渲染内存（Low-Spec，仅 3 处）

| 文件 | 改动 |
|---|---|
| `FA2sp/Ext/CIsoView/Body.cpp` | `CIsoViewExt::BlitText` 的 `textCache` 增加 16 MB 字节预算，超出后整体清空，避免长时间编辑时缓存无限增长 |
| `FA2sp/Miscs/Hooks.DirectDraw.cpp` | `TextRenderer` 文本图集条目数 `2048 → 512`，降低显存占用 |
| `FA2sp/Ext/CIsoView/DirectXCore.cpp` | `IsSaneTextureSize` 单张贴图尺寸上限 `8192 → 2048`，最坏单次分配由 256 MB 降到 16 MB |

除这三处外不改变原有渲染逻辑，也不改动任何 INI 默认值。

### 其他分支改动

- `FA2sp/ExtraWindow/TextPreview.*`：动作 526（彩色字幕）参数位右侧箭头新增「演示字幕」预览，与 FallingStars 的 `ColoredSubtitle` 配置及算法对齐。
- `FAData` 参数体系补充与修正：`GetParamType` 接受来自 `FAData` 的 `TextEffects` 数据，同步中英文 `FALanguage_*.ini`，详见 [`docs/ParamSystem.md`](docs/ParamSystem.md)。
- `tools/validate_fadata_params.py`：离线校验 `FAData_TriggerAndScript.ini` 的参数定义与引用，列出会显示为空下拉框的参数位。
- `tools/local_build.py`：不依赖 MSBuild、直接调用 `cl/rc/link` 的命令行构建脚本（支持 `--config debug|release`）。
- 启动框显示名称改为 `HDM Edition 1.5.3 FSSEX`（`FA2sp/FA2sp.Constants.h`）。

## 构建

- 环境：Visual Studio 2022（v143）、`/std:c++20`、Windows SDK。
- 打开 `FA2sp.sln`，选择 `Debug|Win32` 或 `Release|Win32` 构建；
- 或命令行：`python tools/local_build.py --config release --jobs 8`，产物位于 `local_build/out-release/FA2sp.dll`。
- `FA2pp`、`MFC42`、`lexilla`、`scintilla` 等第三方源码已按上游锁定版本直接内置于仓库，无需拉取子模块。

## 许可与来源

- 本项目沿用上游 [`LICENSE`](LICENSE)（AGPL-3.0）。
- 上游来源、commit 与内置依赖版本见 [`SOURCE_INFO.txt`](SOURCE_INFO.txt)。

---

## 上游 README 原文

[![Github All Releases](https://img.shields.io/github/downloads/secsome/FA2sp/total.svg?label=Downloads&style=flat-square)](https://github.com/secsome/FA2sp/releases)
[![Workflow](https://img.shields.io/github/actions/workflow/status/secsome/FA2sp/nighty.yml?label=Nighty%20Build&style=flat-square)](https://github.com/secsome/FA2sp/actions)
[![license](https://img.shields.io/github/license/secsome/FA2sp?label=License&style=flat-square)](https://www.gnu.org/licenses/agpl-3.0.en.html)

> NOTICE: As EA has released the source code of FA2, this project will be no longer maintained, I will work on migrating features based on the source code.

# FA2sp
...is an engine extension project launched by secsome and aimed at providing a set of new features and fixes for **FinalAlert2** based on [FA2pp](https://github.com/secsome/FA2pp) and [Syringe](https://github.com/Ares-Developers/Syringe) to allow injecting code.

While FA2sp is independent of FA2Ext by AlexB, you cannot use FA2sp with using FA2Ext.

Currently, FA2sp uses `Visual Studio 2022 (v143)` with `/std:c++20` to build the lastest versions.

Due to the limited energy of developers, starting from version 1.6.0, FA2sp will no longer provide support for any version other than Yuri's Revenge 1.01 and mods based on it. Please understand.

You can also try the other modern map editors launched by the community, for example, [World Altering Editor](https://github.com/Rampastring/WorldAlteringEditor) .

Downloads
---------

You can choose one of the following:
- [Latest stable branch build](https://github.com/secsome/FA2sp/releases/latest)
- [Latest development branch builds](https://github.com/secsome/FA2sp/releases)
- [Latest development branch nightly](https://nightly.link/secsome/FA2sp/blob/develop/.github/workflows/nightly.yml)
- Individual new feature builds (for testing) can be found in [pull requests](https://github.com/secsome/FA2sp/pulls)

Changelog
---------

You can check the full changelog [here](./CHANGELOG.md).

Document
---------

You can check the document [here](./DOCUMENT.md).

[Unexplored](./UNEXPLORED.md)
---------
