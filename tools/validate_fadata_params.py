#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
按 FA2sp 源码的真实规则复算 FAData 参数链路，找出会显示空下拉框的参数位。

规则来源（FA2sp-HE 1.5.3）：
  动作行 CNewTrigger.cpp:3542 = 14 段，P1..P7 = [1..7]，描述 [10]
  事件行 CNewTrigger.cpp:3385 =  9 段，P1..P3 = [1..3]，描述 [5]
  事件 P3 只在 P1 生效后的值等于 ParamTypes 第三段(code)时启用  (CNewTrigger.cpp:3417)
  Pn>0 显示控件；=0 不用；<0 固定为 |n|                          (CNewTrigger.cpp:3582)
  Pn 查 <Language>-ParamTypes -> "显示名,loader[,code]"          (CNewTrigger.cpp:3561)
  loader 交给 LoadParams                                          (CNewTrigger.cpp:3626)
  loader<500 只认 0..20，其余静默空框                             (Common.cpp:289-366)
  loader>=500 查 NewParamTypes -> 段名,LoadFrom,StrictOrder,ShowUIName,UseValue
  TextEffects(rules) 与 PageIndex 是硬拦截                        (Common.cpp:384/390)
  LoadFrom 0..10                                                  (Common.cpp:1528)
  键或值为空的条目被跳过                                           (MultimapHelper.cpp:272)

用法：
  python tools/validate_fadata_params.py <FAData_TriggerAndScript.ini> [动作号]
"""

import sys
import os
from collections import OrderedDict

HARDCODED_LOADERS = set(range(0, 21))


def load_ini(path):
    raw = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'gbk', 'utf-8'):
        try:
            text = raw.decode(enc)
            break
        except UnicodeDecodeError:
            continue
    else:
        raise SystemExit('无法解码: %s' % path)

    sec, data = None, OrderedDict()
    for ln in text.splitlines():
        s = ln.strip()
        if not s or s.startswith(';'):
            continue
        if s.startswith('[') and s.endswith(']'):
            sec = s[1:-1].strip()
            data.setdefault(sec, OrderedDict())
        elif sec is not None and '=' in s:
            k, v = s.split('=', 1)
            data[sec][k.strip()] = v.strip()
    return data


def split_n(s, n):
    """等价 FString::SplitString(s, n-1)：全量切分后补空到 n 段。"""
    f = [x.strip() for x in s.split(',')]
    while len(f) < n:
        f.append('')
    return f


def resolve(pt, cn, npt):
    """把一个参数号解析成 (ok, 说明)。ok=False 表示界面会是空框。"""
    if pt not in cn:
        return False, 'ParamTypes 无键 %s' % pt
    parts = cn[pt].split(',')
    name = parts[0]
    loader = parts[1].strip() if len(parts) > 1 else ''
    if not loader:
        return False, '%s 的 loader 为空' % name
    if not loader.isdigit():
        return False, '%s 的 loader 非数字: %r' % (name, loader)
    L = int(loader)
    if L < 500:
        if L not in HARDCODED_LOADERS:
            return False, '%s loader=%d 落在 21..499 死区' % (name, L)
        return True, '%s -> 硬编码 case %d' % (name, L)
    if loader not in npt:
        return False, '%s loader=%s 不在 NewParamTypes' % (name, loader)
    a = split_n(npt[loader], 5)
    return True, '%s -> %s(%s)' % (name, loader, npt[loader])


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else 'FAData_TriggerAndScript.ini'
    if not os.path.exists(path):
        raise SystemExit('找不到 %s' % path)

    d = load_ini(path)
    for n in ('Chinese-ParamTypes', 'English-ParamTypes', 'NewParamTypes'):
        if n not in d:
            raise SystemExit('缺少段 [%s]' % n)

    cn, en, npt = d['Chinese-ParamTypes'], d['English-ParamTypes'], d['NewParamTypes']
    sections = set(d)

    print('=' * 74)
    print('文件: %s' % path)
    print('段数: %d' % len(d))
    print('=' * 74)

    # --- 1. 双语键一致性 ---
    print('\n[1] ParamTypes 双语键')
    print('    英文 %d / 中文 %d' % (len(en), len(cn)))
    print('    仅英文有: %s' % (sorted(set(en) - set(cn)) or '无'))
    print('    仅中文有: %s' % (sorted(set(cn) - set(en)) or '无'))

    # --- 2. 每个 ParamTypes 条目自身的有效性 ---
    print('\n[2] ParamTypes 条目自检')
    bad = 0
    for label, table in (('中文', cn), ('英文', en)):
        for k, v in table.items():
            parts = v.split(',')
            loader = parts[1].strip() if len(parts) > 1 else ''
            why = None
            if not loader:
                why = 'loader 为空'
            elif not loader.isdigit():
                why = 'loader 非数字（注释混入？）'
            elif int(loader) < 500 and int(loader) not in HARDCODED_LOADERS:
                why = 'loader=%s 在 21..499 死区' % loader
            elif int(loader) >= 500 and loader not in npt:
                why = 'NewParamTypes 缺 %s' % loader
            if why:
                bad += 1
                print('    ✗ %s %s = %-28s %s' % (label, k, v, why))
    if not bad:
        print('    全部有效 ✓')

    # --- 3. 动作/事件逐参数位复算 ---
    print('\n[3] 动作/事件参数位复算')
    problems = []
    rows = 0

    for sec in ('Chinese-ActionsRA2', 'English-ActionsRA2'):
        if sec not in d:
            continue
        for key, row in d[sec].items():
            if not key.lstrip('-').isdigit():
                continue
            rows += 1
            f = split_n(row, 14)
            nfield = len(row.split(','))
            if nfield < 14:
                problems.append((sec, key, '-', '动作行只有 %d 段（需 14）' % nfield))
            for i in range(7):
                pt = f[i + 1]
                if not pt:
                    continue
                if not pt.lstrip('-').isdigit():
                    problems.append((sec, key, 'P%d' % (i + 1), '参数位不是整数: %r' % pt))
                    continue
                if int(pt) <= 0:
                    continue
                ok, why = resolve(pt, cn, npt)
                if not ok:
                    problems.append((sec, key, 'P%d' % (i + 1), why))

    for sec in ('Chinese-EventsRA2', 'English-EventsRA2'):
        if sec not in d:
            continue
        for key, row in d[sec].items():
            if not key.lstrip('-').isdigit():
                continue
            rows += 1
            f = split_n(row, 9)
            nfield = len(row.split(','))
            if nfield < 9:
                problems.append((sec, key, '-', '事件行只有 %d 段（需 9）' % nfield))
            # P1
            code = '0'
            pt1 = f[1]
            if pt1.lstrip('-').isdigit() and int(pt1) > 0:
                parts = cn.get(pt1, '').split(',')
                if len(parts) == 3:
                    code = parts[2].strip()
                ok, why = resolve(pt1, cn, npt)
                if not ok:
                    problems.append((sec, key, 'P1', why))
            # P2
            pt2 = f[2]
            if pt2.lstrip('-').isdigit() and int(pt2) > 0:
                ok, why = resolve(pt2, cn, npt)
                if not ok:
                    problems.append((sec, key, 'P2', why))
            # P3 仅在 P1 的 code=="2" 时启用
            pt3 = f[3]
            if code == '2' and pt3.lstrip('-').isdigit() and int(pt3) > 0:
                ok, why = resolve(pt3, cn, npt)
                if not ok:
                    problems.append((sec, key, 'P3', why))

    print('    扫描 %d 行' % rows)
    if problems:
        print('    有问题的参数位: %d' % len(problems))
        for sec, key, p, why in problems:
            print('    ✗ %-18s %-4s %-3s %s' % (sec, key, p, why))
    else:
        print('    全部通过 ✓')

    # --- 4. 指定动作/事件的完整链路 ---
    target = sys.argv[2] if len(sys.argv) > 2 else '526'
    print('\n[4] 链路跟踪: %s' % target)
    if target in d.get('Chinese-ActionsRA2', {}):
        row = d['Chinese-ActionsRA2'][target]
        f = split_n(row, 14)
        print('    动作 %s = %s  (%d 段)' % (target, f[0], len(row.split(','))))
        for i in range(7):
            pt = f[i + 1]
            if not pt or not pt.lstrip('-').isdigit() or int(pt) <= 0:
                print('      P%d = %-6s 不显示/固定' % (i + 1, pt))
                continue
            ok, why = resolve(pt, cn, npt)
            print('      P%d = %-6s %s %s' % (i + 1, pt, '✓' if ok else '✗', why))
            if ok and ',' in cn.get(pt, ''):
                loader = cn[pt].split(',')[1].strip()
                if loader.isdigit() and int(loader) >= 500:
                    a = split_n(npt[loader], 5)
                    if a[1] in ('0', 'fadata'):
                        for cand in (a[0], 'Chinese-' + a[0]):
                            if cand in d:
                                print('         段 [%s] 共 %d 条，前 4 条:' % (cand, len(d[cand])))
                                for k, v in list(d[cand].items())[:4]:
                                    print('           %s - %s' % (k, v))
                                break
                        else:
                            print('         段 [%s] 不存在 → 空下拉' % a[0])
    elif target in d.get('Chinese-EventsRA2', {}):
        row = d['Chinese-EventsRA2'][target]
        f = split_n(row, 9)
        print('    事件 %s = %s  (%d 段)' % (target, f[0], len(row.split(','))))
        for i in (1, 2, 3):
            pt = f[i]
            ok, why = resolve(pt, cn, npt) if pt.lstrip('-').isdigit() and int(pt) > 0 \
                else (True, '不显示/固定')
            print('      P%d = %-6s %s %s' % (i, pt, '✓' if ok else '✗', why))
    else:
        print('    未找到 %s' % target)

    print()


if __name__ == '__main__':
    main()
