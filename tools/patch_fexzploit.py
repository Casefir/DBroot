#!/usr/bin/env python3
"""Patch the decompiled Singularity-Fexz tree into the Fexzploit / DBroot build."""
import os
import re
import subprocess
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '/tmp/fexz_build'
CERT_SHA256 = '9041217c1ecde5f2e9d4b76302627c4514dc4c853bedf8f269902280a53fb43c'


def read(p):
    with open(p, 'r', encoding='utf-8') as f:
        return f.read()


def write(p, s):
    with open(p, 'w', encoding='utf-8') as f:
        f.write(s)


# 1. DBROOT boot animation
os.makedirs(os.path.join(ROOT, 'assets/bootanimation'), exist_ok=True)
subprocess.check_call([sys.executable, os.path.join(os.path.dirname(__file__), 'gen_dbroot_glb.py'),
                       os.path.join(ROOT, 'assets/bootanimation/dbroot.glb')])
fexz_glb = os.path.join(ROOT, 'assets/bootanimation/fexz.glb')
if os.path.exists(fexz_glb):
    os.remove(fexz_glb)

# 2. app label + apktool metadata
sp = os.path.join(ROOT, 'res/values/strings.xml')
s = read(sp)
s = s.replace('<string name="app_name">DBroot by casefir</string>',
              '<string name="app_name">DBroot</string>')
write(sp, s)

yp = os.path.join(ROOT, 'apktool.yml')
y = read(yp)
y = y.replace('apkFileName: Singularity-Fexz.apk', 'apkFileName: Fexzploit.apk')
y = y.replace('versionCode: 66', 'versionCode: 67')
y = y.replace('versionName: 1.0.12', 'versionName: Fexzploit')
write(yp, y)

# 3. smali string renames
for dirpath, _, files in os.walk(os.path.join(ROOT, 'smali')):
    for fn in files:
        if not fn.endswith('.smali'):
            continue
        p = os.path.join(dirpath, fn)
        orig = read(p)
        s = orig
        s = s.replace('const-string v0, "FEXZ"', 'const-string v0, "DBROOT"')
        s = s.replace('const-string v2, "FEXZ"', 'const-string v2, "DBROOT"')
        s = s.replace('const-string v13, "FEXZ"', 'const-string v13, "DBROOT"')
        s = s.replace('const-string v4, "FEXZ"', 'const-string v4, "DBROOT"')
        s = s.replace('const-string v1, "FEXZ"', 'const-string v1, "DBROOT"')
        s = s.replace('"fexz.glb"', '"dbroot.glb"')
        s = s.replace('"Fexz"', '"DBroot"')
        s = s.replace('"DBroot by casefir"', '"DBroot"')
        s = s.replace('bootanimation/singularity-blackhole.glb', 'bootanimation/dbroot.glb')
        if s != orig:
            write(p, s)

# Any remaining "FEXZ" default pref / enum names
for dirpath, _, files in os.walk(os.path.join(ROOT, 'smali')):
    for fn in files:
        if not fn.endswith('.smali'):
            continue
        p = os.path.join(dirpath, fn)
        s = read(p)
        if '"FEXZ"' in s:
            s = s.replace('"FEXZ"', '"DBROOT"')
            write(p, s)

# 4. Fix Quest 3S routing in MainActivity.o()
mp = os.path.join(ROOT, 'smali/com/lumi/singularity/ui/activities/MainActivity.smali')
m = read(mp)
old_block = '''    :cond_4
    const-string v1, "5314533"

    invoke-virtual {v0, v1}, Ljava/lang/String;->startsWith(Ljava/lang/String;)Z

    move-result v1

    if-eqz v1, :cond_5

    const-string v1, "53145330034700520"

    invoke-virtual {v0, v1}, Ljava/lang/String;->compareTo(Ljava/lang/String;)I

    move-result v1

    if-ltz v1, :cond_7

    const-string v0, "lantern_v210"

    return-object v0

    :cond_5
    const-string v1, "418321"

    invoke-virtual {v0, v1}, Ljava/lang/String;->startsWith(Ljava/lang/String;)Z

    move-result v1

    if-eqz v1, :cond_7

    const-string v1, "4183210022500610"

    invoke-virtual {v0, v1}, Ljava/lang/String;->compareTo(Ljava/lang/String;)I

    move-result v1

    if-ltz v1, :cond_6

    const-string v0, "lantern_v210"

    return-object v0

    :cond_6
    const-string v1, "4183210024500610"

    invoke-virtual {v0, v1}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z

    move-result v1

    if-eqz v1, :cond_7

    const-string v0, "cve52910_v210"

    return-object v0

    :cond_7
    const/4 v0, 0x0'''

new_block = '''    :cond_4
    const-string v1, "5314533"

    invoke-virtual {v0, v1}, Ljava/lang/String;->startsWith(Ljava/lang/String;)Z

    move-result v1

    if-eqz v1, :cond_5

    const-string v1, "53145330034700520"

    invoke-virtual {v0, v1}, Ljava/lang/String;->compareTo(Ljava/lang/String;)I

    move-result v1

    if-ltz v1, :cond_7

    const-string v0, "lantern_v210"

    return-object v0

    :cond_5
    const-string v1, "418321"

    invoke-virtual {v0, v1}, Ljava/lang/String;->startsWith(Ljava/lang/String;)Z

    move-result v1

    if-eqz v1, :cond_7

    const-string v1, "4183210024500610"

    invoke-virtual {v0, v1}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z

    move-result v1

    if-eqz v1, :cond_6

    const-string v0, "cve52910_v210"

    return-object v0

    :cond_6
    const-string v0, "lantern_v210"

    return-object v0

    :cond_7
    const/4 v0, 0x0'''

if old_block not in m:
    raise SystemExit('MainActivity routing block not found')
m = m.replace(old_block, new_block)
write(mp, m)

# 5. Update the expected signing certificate SHA-256 (sw0.N XOR sw0.M)
sw = os.path.join(ROOT, 'smali/sw0.smali')
lines = read(sw).splitlines()


def get_array(name):
    for i, l in enumerate(lines):
        if l.strip() == ':' + name:
            out = []
            for l2 in lines[i + 1:]:
                if '.end array-data' in l2:
                    return out
                if 't' in l2 and ('0x' in l2 or '-0x' in l2):
                    v = int(l2.strip().rstrip('t'), 16)
                    if v > 127:
                        v -= 256
                    out.append(v & 0xff)
    raise SystemExit('array not found: ' + name)


hash_bytes = bytes.fromhex(CERT_SHA256)
# Pick a new XOR key M' so every N' byte has a clean smali hex literal
# (smali's lexer rejects hex byte literals that end in the hex digit 'e').
M = []
for r in range(12):
    positions = [i for i in range(32) if i % 12 == r]
    for cand in range(1, 256):
        if (cand & 0xf) == 0xe:
            continue
        if all((((hash_bytes[i] ^ cand) & 0xf) != 0xe) for i in positions):
            M.append(cand)
            break
    else:
        raise SystemExit('no candidate XOR byte')
N = [hash_bytes[i] ^ M[i % 12] for i in range(32)]

def replace_array(name, values):
    start = None
    for i, l in enumerate(lines):
        if l.strip() == ':' + name:
            start = i
            break
    if start is None:
        raise SystemExit(name + ' not found')
    end = None
    for k in range(start + 1, len(lines)):
        if '.end array-data' in lines[k]:
            end = k
            break
    header = start + 1
    for k in range(start + 1, end):
        if '.array-data' in lines[k]:
            header = k
            break
    new_lines = []
    for v in values:
        if v >= 128:
            lit = f'        -0x{256 - v:x}t'
        else:
            lit = f'        0x{v:x}t'
        new_lines.append(lit)
    lines[header + 1:end] = new_lines

replace_array('array_c', M)
replace_array('array_d', N)
write(sw, '\n'.join(lines) + '\n')

# Apktool decodes both assets.dex and assets/fugu/e2e.dex into smali_assets/,
# which duplicates q3/* on rebuild. Keep the raw assets/fugu/e2e.dex file and
# drop the duplicate smali tree; smali_assets/q3 supplies top-level assets.dex.
dup = os.path.join(ROOT, 'smali_assets/fugu')
if os.path.isdir(dup):
    import shutil
    shutil.rmtree(dup)

print('patched', ROOT, 'cert', CERT_SHA256)
