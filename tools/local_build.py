#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
FA2sp 命令行构建脚本（直接调用 cl / rc / link，不经 MSBuild）

按 FA2sp.vcxproj 中的 Win32 配置逐项复刻编译参数，用于在无法使用
MSBuild 的环境（或只想快速编一个 DLL）时产出 FA2sp.dll。

工具链定位
----------
依次按以下顺序确定 MSVC / Windows SDK：
  1. 环境变量：FA2SP_MSVC_DIR、FA2SP_SDK_DIR、FA2SP_SDK_VER
  2. 通过 vswhere.exe 查找已安装 Visual Studio 的最新 MSVC
  3. 在常见目录（各盘符 \\Windows Kits\\10）查找 SDK

用法
----
    python tools/local_build.py                 # 全量构建 Debug
    python tools/local_build.py --config release --jobs 8
    python tools/local_build.py --only CNewTag  # 只编译名字含 CNewTag 的源文件（语法检查）

产物
----
    local_build/obj-release/*.obj  →  local_build/out-release/FA2sp.dll   (release)
    local_build/obj/*.obj          →  local_build/out/FA2sp.dll           (debug)
"""

import os
import re
import sys
import time
import shutil
import argparse
import subprocess
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _has_cl(path):
    return os.path.isfile(os.path.join(path, "bin", "Hostx64", "x86", "cl.exe"))


def _find_msvc():
    env = os.environ.get("FA2SP_MSVC_DIR")
    if env:
        return env
    vswhere = os.path.join(
        os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
        "Microsoft Visual Studio", "Installer", "vswhere.exe")
    vs_roots = []
    if os.path.isfile(vswhere):
        p = subprocess.run(
            [vswhere, "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
             "-property", "installationPath", "-latest"],
            capture_output=True, text=True, encoding="mbcs", errors="replace")
        vs_roots += [x.strip() for x in (p.stdout or "").splitlines() if x.strip()]
    else:
        for pf in (os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                   os.environ.get("ProgramFiles", r"C:\Program Files")):
            for v in ("2022", "2019"):
                vs_roots.append(os.path.join(pf, "Microsoft Visual Studio", v))
    for vs in vs_roots:
        tools = os.path.join(vs, "VC", "Tools", "MSVC")
        if not os.path.isdir(tools):
            continue
        for ver in sorted(os.listdir(tools), reverse=True):
            cand = os.path.join(tools, ver)
            if _has_cl(cand):
                return cand
    raise SystemExit("未找到 MSVC 工具链；可设置环境变量 FA2SP_MSVC_DIR 指向 VC\\Tools\\MSVC\\<版本>")


def _sdk_version_ok(root, ver):
    inc = os.path.join(root, "Include", ver)
    return (os.path.isfile(os.path.join(root, "bin", ver, "x86", "rc.exe"))
            and os.path.isdir(os.path.join(inc, "um"))
            and os.path.isdir(os.path.join(inc, "shared")))


def _find_sdk():
    root = os.environ.get("FA2SP_SDK_DIR")
    want = os.environ.get("FA2SP_SDK_VER")
    if root and want:
        return root, want
    if not root:
        cands = []
        for d in "CDEFGHIJKLMNOPQRSTUVWXYZAB":
            p = d + r":\Windows Kits\10"
            if os.path.isdir(p):
                cands.append(p)
        cands.append(os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Windows Kits", "10"))
        root = next((p for p in cands if os.path.isdir(os.path.join(p, "Include"))
                     and os.path.isdir(os.path.join(p, "bin"))), None)
    if not root:
        raise SystemExit("未找到 Windows SDK；可设置 FA2SP_SDK_DIR / FA2SP_SDK_VER")
    if not want:
        vers = [v for v in os.listdir(os.path.join(root, "Include")) if _sdk_version_ok(root, v)]
        if not vers:
            raise SystemExit(f"Windows SDK 目录不完整：{root}")
        want = sorted(vers, key=lambda s: [int(x) for x in s.split(".") if x.isdigit()], reverse=True)[0]
    return root, want


MSVC = _find_msvc()
SDK, SDK_VER = _find_sdk()

BIN = os.path.join(MSVC, "bin", "Hostx64", "x86")
CL = os.path.join(BIN, "cl.exe")
LINK = os.path.join(BIN, "link.exe")
RC = os.path.join(SDK, "bin", SDK_VER, "x86", "rc.exe")

OBJ_DIR = os.path.join(ROOT, "local_build", "obj")
OUT_DIR = os.path.join(ROOT, "local_build", "out")

# Set from --config; affects optimisation flags, NDEBUG and output folders.
RELEASE = False

# vcxproj Debug|Win32 的关键参数（见 FA2sp.vcxproj 第 163-200 行）
DEFINES = ["WIN32", "_CRT_SECURE_NO_WARNINGS", "_X86_", "NOMINMAX", "SYR_VER=2"]
DISABLE_WARN = "4065;4530;4731;4244;4114;4172;4018;4390;4091;6269;28159;26812;28251;26495"

PROJECT_INCLUDES = [
    r"glad\include",
    r"MFC42\include",
    r"FA2pp",
    r"lexilla\include",
    r"scintilla\include",
    r"httplib",
    r"json",
]

PACKAGE_INCLUDES = [
    r"packages\openssl-vc142.1.1.0\build\native\include",
    r"packages\lua.5.4.8\build\native\include",
]

LIB_DIRS = [
    r"MFC42\lib",
    r"Debug",
    r"packages\openssl-vc142.1.1.0\build\native\bin",
    r"packages\lua.5.4.8\build\native\lib\Win32\vc143\Static\Debug",
    r"packages\lua.5.4.8\build\native\lib\Win32\vc143\Static\Release",
    r"packages\lua.5.4.8\build\native\lib\Win32\vc142\Static\Debug",
    r"packages\lua.5.4.8\build\native\lib\Win32\vc142\Static\Release",
]

LIBS = [
    "DbgHelp.lib",
    "legacy_stdio_definitions.lib",
    "CncVxlRenderText.lib",
    "libssl.lib",
    "libcrypto.lib",
    "lua.lib",
    "Scintilla.lib",
    "lexilla.lib",
]

SYSTEM_LIBS = [
    "kernel32.lib", "user32.lib", "gdi32.lib", "winspool.lib", "comdlg32.lib",
    "advapi32.lib", "shell32.lib", "ole32.lib", "oleaut32.lib", "uuid.lib",
    "odbc32.lib", "odbccp32.lib", "comctl32.lib", "imm32.lib", "version.lib",
    "shlwapi.lib", "winmm.lib", "ws2_32.lib", "crypt32.lib", "msimg32.lib",
    "d3d11.lib", "dxgi.lib", "d3dcompiler.lib", "opengl32.lib", "gdiplus.lib",
    "urlmon.lib", "wininet.lib", "userenv.lib", "psapi.lib", "dbghelp.lib",
]


def build_env():
    env = dict(os.environ)
    inc = [
        os.path.join(MSVC, "include"),
        os.path.join(SDK, "Include", SDK_VER, "ucrt"),
        os.path.join(SDK, "Include", SDK_VER, "shared"),
        os.path.join(SDK, "Include", SDK_VER, "um"),
        os.path.join(SDK, "Include", SDK_VER, "winrt"),
    ]
    inc += [os.path.join(ROOT, p) for p in PROJECT_INCLUDES + PACKAGE_INCLUDES]
    lib = [
        os.path.join(MSVC, "lib", "x86"),
        os.path.join(SDK, "Lib", SDK_VER, "ucrt", "x86"),
        os.path.join(SDK, "Lib", SDK_VER, "um", "x86"),
    ]
    # The project ships both Debug\ and Release\ import/static libs; pick the
    # matching set so /MT release objects do not collide with /MTd debug libs.
    cfg_lib_dir = "Release" if RELEASE else "Debug"
    lib += [os.path.join(ROOT, cfg_lib_dir if p == "Debug" else p) for p in LIB_DIRS]
    env["INCLUDE"] = ";".join(inc)
    env["LIB"] = ";".join(lib)
    env["PATH"] = BIN + ";" + os.path.join(SDK, "bin", SDK_VER, "x86") + ";" + env.get("PATH", "")
    # 清掉可能干扰 cl 的代理变量
    for k in ("HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy", "ALL_PROXY", "all_proxy"):
        env.pop(k, None)
    return env


def parse_sources():
    proj = os.path.join(ROOT, "FA2sp.vcxproj")
    s = open(proj, encoding="utf-8-sig").read()
    cpp = re.findall(r'<ClCompile Include="([^"]+)"', s)
    res = re.findall(r'<ResourceCompile Include="([^"]+)"', s)
    return cpp, res


def obj_name(src):
    # 与 vcxproj 的 <ObjectFileName>$(IntDir)\%(RelativeDir)</ObjectFileName> 类似：
    # 用扁平化名字避免同名 Body.cpp 冲突
    rel = src.replace("/", "\\")
    flat = rel.replace("\\", "_")
    return flat + ".obj"


def compile_one(env, src, only=None):
    if only and only.lower() not in src.lower():
        return ("skip", src, 0.0, "")
    src_abs = os.path.join(ROOT, src)
    obj = os.path.join(OBJ_DIR, obj_name(src))
    # vcxproj 里三个配置都是 <ExceptionHandling>false</ExceptionHandling>，
    # 即 /EHsc-。这里统一改为 /EHsc，让源码里的 try/catch 真正注册帧处理程序。
    cmd = [CL, "/nologo", "/c", "/std:c++20", "/MT", "/W3", "/EHsc",
           "/source-charset:gbk", "/bigobj", "/permissive-", "/Zc:__cplusplus"]
    if RELEASE:
        cmd += ["/O2", "/Gy"]
    else:
        cmd += ["/Od"]
    defines = list(DEFINES)
    if RELEASE:
        defines.append("NDEBUG")
    cmd += ["/D" + d for d in defines]
    cmd += ["/wd" + w for w in DISABLE_WARN.split(";") if w]
    cmd += ["/Fd" + os.path.join(OBJ_DIR, "FA2sp.pdb"),
            "/Fo" + obj, src_abs]
    t0 = time.time()
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True,
                       errors="replace")
    return ("skip" if only and only.lower() not in src.lower() else ("ok" if p.returncode == 0 else "fail"),
            src, time.time() - t0, (p.stdout or "") + (p.stderr or ""))


def compile_res(env, src):
    src_abs = os.path.join(ROOT, src)
    out = os.path.join(OBJ_DIR, obj_name(src)[:-4] + ".res")
    cmd = [RC, "/nologo", "/fo" + out]
    for d in PROJECT_INCLUDES + PACKAGE_INCLUDES + ["FA2sp/UI"]:
        cmd.append("/i" + os.path.join(ROOT, d))
    cmd.append(src_abs)
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True,
                       errors="replace")
    return ("ok" if p.returncode == 0 else "fail", src, 0.0, (p.stdout or "") + (p.stderr or ""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default=None, help="只编译文件名含该子串的源文件")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--no-link", action="store_true")
    ap.add_argument("--config", choices=["debug", "release"], default="debug",
                    help="debug: /Od 不带 NDEBUG；release: /O2 并定义 NDEBUG")
    args = ap.parse_args()

    global RELEASE, OBJ_DIR, OUT_DIR
    RELEASE = args.config == "release"
    if RELEASE:
        OBJ_DIR = os.path.join(ROOT, "local_build", "obj-release")
        OUT_DIR = os.path.join(ROOT, "local_build", "out-release")

    for d in (OBJ_DIR, OUT_DIR):
        os.makedirs(d, exist_ok=True)

    env = build_env()
    cpp, res = parse_sources()
    print(f"源文件 {len(cpp)} 个，资源 {len(res)} 个，并行 {args.jobs}")

    fails = []
    t0 = time.time()
    with ThreadPoolExecutor(max_workers=args.jobs) as ex:
        futs = [ex.submit(compile_one, env, s, args.only) for s in cpp]
        done = 0
        for f in futs:
            st, src, dt, out = f.result()
            done += 1
            if st == "fail":
                fails.append((src, out))
                print(f"[FAIL] {src}")
            elif st == "ok" and done % 20 == 0:
                print(f"  ... {done}/{len(cpp)}")

    print(f"编译完成，用时 {time.time()-t0:.1f}s，失败 {len(fails)}")
    for src, out in fails[:5]:
        print("=" * 60)
        print(src)
        print(out[-3000:])

    if fails or args.no_link or args.only:
        return 1 if fails else 0

    # 资源
    print("编译资源 ...")
    res_files = []
    with ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for f in [ex.submit(compile_res, env, s) for s in res]:
            st, src, dt, out = f.result()
            if st == "fail":
                fails.append((src, out))
                print(f"[FAIL rc] {src}\n{out[-800:]}")
            else:
                res_files.append(os.path.join(OBJ_DIR, obj_name(src)[:-4] + ".res"))

    objs = [os.path.join(OBJ_DIR, obj_name(s)) for s in cpp]
    objs = [o for o in objs if os.path.exists(o)]

    dll = os.path.join(OUT_DIR, "FA2sp.dll")
    cmd = [LINK, "/nologo", "/DLL", "/SUBSYSTEM:CONSOLE", "/SAFESEH:NO",
           "/DEBUG", "/OPT:REF", "/OPT:ICF",
           "/OUT:" + dll,
           "/PDB:" + os.path.join(OUT_DIR, "FA2sp.pdb"),
           "/IMPLIB:" + os.path.join(OUT_DIR, "FA2sp.lib")] + objs + res_files + LIBS + SYSTEM_LIBS
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
    print(p.stdout[-4000:])
    if p.returncode != 0:
        print(p.stderr[-4000:])
        print("链接失败")
        return 2
    print("链接成功 ->", dll, os.path.getsize(dll), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
