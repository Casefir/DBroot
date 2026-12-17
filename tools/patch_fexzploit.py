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

# 6. Add a DBroot website card that opens the GitHub Pages site
site_content = '''.class public final Lfexz/DbrootSiteContent;
.super Ljava/lang/Object;

# interfaces
.implements Lmc0;


# direct methods
.method public constructor <init>()V
    .locals 0

    invoke-direct {p0}, Ljava/lang/Object;-><init>()V

    return-void
.end method


# virtual methods
.method public final g(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;
    .locals 3

    check-cast p1, Led0;

    check-cast p2, Ljava/lang/Integer;

    invoke-virtual {p2}, Ljava/lang/Object;->getClass()Ljava/lang/Class;

    invoke-virtual {p2}, Ljava/lang/Integer;->intValue()I

    move-result v0

    or-int/lit8 v1, v0, 0x1

    invoke-static {v1}, Lly;->U(I)I

    move-result v1

    const-string v2, "DBroot Website"

    const-string v0, "Tap to open casefir.github.io/DBroot"

    sget-object p0, Lel0;->f:Lvr;

    invoke-static {v2, v0, p0, p1, v1}, Lbi;->a(Ljava/lang/String;Ljava/lang/String;Lvr;Led0;I)V

    sget-object p0, Lz92;->a:Lz92;

    return-object p0
.end method
'''

site_click = '''.class public final Lfexz/DbrootSiteClick;
.super Ljava/lang/Object;

# interfaces
.implements Lxb0;


# instance fields
.field public final synthetic e:Landroid/content/Context;


# direct methods
.method public constructor <init>(Landroid/content/Context;)V
    .locals 0

    invoke-direct {p0}, Ljava/lang/Object;-><init>()V

    iput-object p1, p0, Lfexz/DbrootSiteClick;->e:Landroid/content/Context;

    return-void
.end method


# virtual methods
.method public final a()Ljava/lang/Object;
    .locals 4

    new-instance v0, Landroid/content/Intent;

    const-string v1, "android.intent.action.VIEW"

    const-string v2, "https://casefir.github.io/DBroot/"

    invoke-static {v2}, Landroid/net/Uri;->parse(Ljava/lang/String;)Landroid/net/Uri;

    move-result-object v2

    invoke-direct {v0, v1, v2}, Landroid/content/Intent;-><init>(Ljava/lang/String;Landroid/net/Uri;)V

    const/high16 v1, 0x10000000

    invoke-virtual {v0, v1}, Landroid/content/Intent;->addFlags(I)Landroid/content/Intent;

    iget-object v1, p0, Lfexz/DbrootSiteClick;->e:Landroid/content/Context;

    invoke-virtual {v1, v0}, Landroid/content/Context;->startActivity(Landroid/content/Intent;)V

    sget-object v0, Lz92;->a:Lz92;

    return-object v0
.end method
'''

fexz_dir = os.path.join(ROOT, 'smali/fexz')
os.makedirs(fexz_dir, exist_ok=True)
write(os.path.join(fexz_dir, 'DbrootSiteContent.smali'), site_content)
write(os.path.join(fexz_dir, 'DbrootSiteClick.smali'), site_click)

tfp = os.path.join(ROOT, 'smali/tf.smali')
tf = read(tfp)
if 'Lfexz/DbrootSiteContent;' not in tf:
    anchor = '    move-object/from16 v8, v13\n\n    .line 875\n'
    if anchor not in tf:
        raise SystemExit('tf.smali site card anchor not found')
    site_block = '''    move-object/from16 v8, v13

    move-object/from16 v13, v8

    new-instance v5, Lfexz/DbrootSiteContent;

    invoke-direct {v5}, Lfexz/DbrootSiteContent;-><init>()V

    const v2, 0x13572469

    invoke-static {v2, v5, v6}, Lup;->O(ILuc0;Led0;)Lvr;

    move-result-object v5

    new-instance v0, Lfexz/DbrootSiteClick;

    invoke-direct {v0, v11}, Lfexz/DbrootSiteClick;-><init>(Landroid/content/Context;)V

    const/4 v1, 0x0

    const/4 v2, 0x1

    const/4 v3, 0x0

    const/4 v4, 0x0

    const v7, 0x180000

    const/16 v8, 0x3a

    invoke-static/range {v0 .. v8}, Lmy;->e(Lxb0;Loy0;ZLxf0;Llq1;Lmc0;Led0;II)V

    move-object/from16 v8, v13

    .line 875
'''
    tf = tf.replace(anchor, site_block, 1)
    write(tfp, tf)

# 7. Unsupported / patched Quest 3 / 3S firmware: replace the "Patched on
#    this firmware" label with the experimental CVE-2026-52910 trigger label
#    and force execution through Fugu.
mp = os.path.join(ROOT, 'smali/com/lumi/singularity/ui/activities/MainActivity.smali')
m = read(mp)
if 'cond_dbroot_k_done' not in m:
    old_k = '''.method public final k(Landroid/content/Context;Lj70;Lic0;Lic0;)V
    .locals 9

    .line 1
    invoke-virtual {p1}, Ljava/lang/Object;->getClass()Ljava/lang/Class;'''
    new_k = '''.method public final k(Landroid/content/Context;Lj70;Lic0;Lic0;)V
    .locals 9

    sget-object v0, Landroid/os/Build$VERSION;->INCREMENTAL:Ljava/lang/String;
    const-string v1, "4183210024500610"
    invoke-virtual {v0, v1}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v0
    if-eqz v0, :cond_dbroot_k_not_target
    sget-object p2, Lj70;->e:Lj70;
    goto :cond_dbroot_k_done
    :cond_dbroot_k_not_target
    sget-object v0, Lj70;->f:Lj70;
    if-ne p2, v0, :cond_dbroot_k_done
    invoke-static {p2}, Lcom/lumi/singularity/ui/activities/MainActivity;->q(Lj70;)Z
    move-result v0
    if-eqz v0, :cond_dbroot_k_done
    sget-object v0, Lj70;->e:Lj70;
    invoke-static {v0}, Lcom/lumi/singularity/ui/activities/MainActivity;->r(Lj70;)Z
    move-result v0
    if-nez v0, :cond_dbroot_k_done
    sget-object p2, Lj70;->e:Lj70;
    :cond_dbroot_k_done

    .line 1
    invoke-virtual {p1}, Ljava/lang/Object;->getClass()Ljava/lang/Class;'''
    if old_k not in m:
        raise SystemExit('MainActivity.k anchor not found')
    m = m.replace(old_k, new_k, 1)
    write(mp, m)

gp = os.path.join(ROOT, 'smali/gf2.smali')
g = read(gp)
if 'cond_dbroot_fugu_status' not in g:
    old_fugu = '''    .line 330
    new-instance v6, Ll81;

    move-object/from16 v7, v46

    const/4 v9, 0x0

    invoke-direct {v6, v7, v9}, Ll81;-><init>(Ljava/lang/Object;Ljava/lang/Object;)V'''
    new_fugu = '''    .line 330
    new-instance v6, Ll81;

    move-object/from16 v7, v46

    sget-object v9, Lj70;->f:Lj70;

    invoke-static {v9}, Lcom/lumi/singularity/ui/activities/MainActivity;->q(Lj70;)Z

    move-result v9

    if-eqz v9, :cond_dbroot_fugu_status

    const-string v9, "Experimental CVE-2026-52910 trigger"

    goto :goto_dbroot_fugu_status

    :cond_dbroot_fugu_status
    const/4 v9, 0x0

    :goto_dbroot_fugu_status
    invoke-direct {v6, v7, v9}, Ll81;-><init>(Ljava/lang/Object;Ljava/lang/Object;)V'''
    if old_fugu not in g:
        raise SystemExit('gf2 Fugu status anchor not found')
    g = g.replace(old_fugu, new_fugu, 1)
if 'cond_dbroot_patched' not in g:
    old_patched = '''    :cond_5f
    invoke-static/range {v54 .. v54}, Lcom/lumi/singularity/ui/activities/MainActivity;->q(Lj70;)Z

    move-result v7

    if-eqz v7, :cond_60

    const-string v7, "Patched on this firmware"

    goto :goto_39'''
    new_patched = '''    :cond_5f
    invoke-static/range {v54 .. v54}, Lcom/lumi/singularity/ui/activities/MainActivity;->q(Lj70;)Z

    move-result v7

    if-eqz v7, :cond_60

    const-string v7, "Use Fugu experimental trigger"

    goto :goto_39'''
    if old_patched not in g:
        raise SystemExit('gf2 patched status anchor not found')
    g = g.replace(old_patched, new_patched, 1)
write(gp, g)

print('patched', ROOT, 'cert', CERT_SHA256)
