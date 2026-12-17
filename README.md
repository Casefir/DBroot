# DBroot / Fexzploit by casefir

Modded Singularity builds for Meta Quest 3 and Quest 3S, plus an injectable DBroot Mod Menu for Gorilla Tag fan games.

## Files

- `Singularity.apk` — original, unmodified APK (v1.0.12, version code 66).
- `Singularity-Fexz.apk` — previous Fexz build (aligned and signed, app called "DBroot by casefir").
- `Fexzploit.apk` — DBroot build for Quest 3S build `4183210024500610`. Package ID `casefir.db.root`, version code 67, version name `Fexzploit`, app label **DBroot**. Includes a card that opens the GitHub Pages site `https://casefir.github.io/DBroot/`.
- `docs/index.html` — DBroot docs site at `https://casefir.github.io/DBroot/docs/` with the CVE-2026-52910 guide. Linked from the top nav of the main site.
- `DBrootModMenu.apk` — injectable mod menu app for Gorilla Tag fan games. Package ID `casefir.db.modmenu`, app label **DBroot Mod Menu**.
- `modmenu/` — mod menu source and build:
  - `modmenu/native/dbmenu.c` — injected native menu (IL2CPP mods + GLES2 menu + `eglSwapBuffers` hook).
  - `modmenu/native/dbinject.c` — ARM64 ptrace injector (`dlopen` remote call).
  - `modmenu/native/dbinput.c` — root controller input helper (`/dev/input/event*`).
  - `modmenu/build.sh` — builds all native parts and the APK.
  - `modmenu/camera-mod-example.txt` — example camera mod preset for the import button.
- `tools/gen_dbroot_glb.py`, `tools/gen_font_atlas.py`, `tools/patch_fexzploit.py` — generators and APK patch script for `Fexzploit.apk`.
- `build/fexzploit.keystore` — local signing key for this build (alias `dbroot`, store/key password `dbroot123`).

## Fexzploit build (Quest 3S `4183210024500610`)

- Based on Singularity-Fexz, rebuilt from the decompiled tree, zipaligned, and signed.
- App label changed from "DBroot by casefir" to **DBroot** (manifest label and in-app header).
- New **DBroot boot animation**: `assets/bootanimation/dbroot.glb` replaces `fexz.glb`. It shows a rotating 3D VR headset (orange body, white lens rings and straps, dark front face, matching the site's ASCII headset) above static ASCII-art "DBroot" text in off-white and orange. The boot animation option/preference is `DBROOT` and is the default. The fallback boot asset is `bootanimation/dbroot.glb`.
- **Quest 3S routing fixed:** in the Fexz APK, `4183210024500610` was never sent to `cve52910_v210` because the `>= 4183210022500610` branch returned first. In `Fexzploit.apk`, `4183210024500610` is checked first and maps to `cve52910_v210`; other `418321...` builds map to `lantern_v210`.
- **Signature check updated:** the expected certificate SHA-256 is now `9041217c1ecde5f2e9d4b76302627c4514dc4c853bedf8f269902280a53fb43c` (`CN=DBroot, OU=Fexzploit, O=DBroot, C=US`), matching this build's signing key.
- The Fexz card ("Newer Exploits made by Fexz") is kept.

### Root support and limits

- `Fexzploit.apk` keeps the Lantern (CVE-2026-98260) root flow for the supported Quest 3 / Quest 3S Horizon OS 2.10 builds:
  - Quest 3: `53145330026600520`, `53145330033300520`.
  - Quest 3S: `4183210006000610` through `4183210021300610`.
- Quest 3S build `4183210024500610` uses kernel `5.10.252-g3da587732ff5`, which is patched for Lantern. It is routed only to the **experimental CVE-2026-52910 crash-only trigger** (`assets/fugu/targets/cve52910_v210/trigger`, source in `exploit/cve52910_arm64/`). On unsupported / patched Quest 3 / 3S firmware the app selects the Fugu path automatically, shows "Experimental CVE-2026-52910 trigger" on Fugu, shows "Use Fugu experimental trigger" instead of "Patched on this firmware" on Cheese, and forces execution through Fugu. The trigger does not give root. A successful race makes the headset panic and reboot; if the race misses, the trigger keeps running. Guide: `docs/index.html` (live at `https://casefir.github.io/DBroot/docs/`).
- Newer builds (`4183210022500610` and newer, and Quest 3 `53145330034700520` and newer) are still not rootable. The app uses the experimental trigger path on them instead of showing the patched status.
- Nothing in this repository was run on a Quest headset. Rooting and the crash trigger are not verified on hardware.

## DBroot Mod Menu

`DBrootModMenu.apk` injects a native mod menu into Gorilla Tag fan games that use Unity IL2CPP on arm64. It needs root (`su`).

### Use

1. Install and open **DBroot Mod Menu** on the headset (or sidequest it).
2. Wait for the scan, or type the target game's package name.
3. Pick the mods: Speed Boost, Low Gravity, Freeze Time, FPS Unlock, Tag All (best effort), Long Arms (arm length slider, 1x-5x), Camera Mod (FOV slider + **Import camera mod file** to load a camera preset).
   - Camera mod file format: simple `key=value` text or JSON with `on`, `fov`, `x`, `y`, `z` (also accepts `cam_on`, `cam_fov`, `cam_x`, `cam_y`, `cam_z`). See `modmenu/camera-mod-example.txt`.
4. Tap **INJECT MOD MENU**. The app extracts `libdbmenu.so`, `dbinject`, and `dbinput` to `/data/local/tmp/dbroot`, writes the config and input files into the game's private files directory, restarts the game, attaches to its process with `dbinject`, calls `dlopen()` on `libdbmenu.so`, and starts `dbinput`.
5. **REMOVE** stops `dbinput` and closes the game; the next launch has no menu.

The app has an **Open DBroot site** button that opens `https://casefir.github.io/DBroot/` in the headset browser. The in-game menu footer shows the site URL too.

In-game controls (from the controller through `dbinput`):
- Stick up/down: change row. Stick left/right: adjust value/toggle.
- A (south/trigger): toggle selected row. B (east): hide/show menu.

### How it works

- `libdbmenu.so` is loaded in the game process by `dbinject` (ptrace attach, remote `mmap`, remote `dlopen` using a `svc #0; ret` gadget and `brk #0` return sentinel).
- Its constructor patches `eglSwapBuffers` GOT entries in loaded libraries and draws a GLES2 menu before the frame is swapped.
- Mods use the exported IL2CPP API (`il2cpp_domain_get`, `il2cpp_class_from_name`, `il2cpp_class_get_method_from_name`, `il2cpp_runtime_invoke`):
  - Speed Boost / Freeze Time: `UnityEngine.Time.set_timeScale`.
  - Low Gravity: `UnityEngine.Physics.set_gravity`.
  - FPS Unlock: `UnityEngine.QualitySettings.set_vSyncCount(0)` and `UnityEngine.Application.set_targetFrameRate(-1)`.
  - Tag All: best-effort scan for a `Tagger`/`GameManager` class with `TagAll`/`TagAllPlayers`/`TagAllGorillas`/`TagEveryone`.
  - Long Arms: finds the player rig (`Player`, `VRRig`, `GorillaPlayer`, and other common names) and scales `arm`/`hand` transforms' local scale by the arm length factor.
  - Camera Mod: `UnityEngine.Camera.get_main`, applies `set_fieldOfView` and a position offset (`cam_x`, `cam_y`, `cam_z`) to the main camera transform; restores the original values when turned off.
- `dbinput` reads `/dev/input/event*` as root and writes a 16-byte state file into the game's `files/` directory; the library reads it each frame.

### Rebuild

```bash
bash modmenu/build.sh
```

`Fexzploit.apk` can be rebuilt from the decompiled Fexz tree with:

```bash
python3 tools/patch_fexzploit.py /tmp/fexz_build
java -jar /tmp/tools/apktool.jar b /tmp/fexz_build -o /tmp/Fexzploit-unsigned.apk -p /tmp/dbroot_framework
zipalign -f -p 4 /tmp/Fexzploit-unsigned.apk /tmp/Fexzploit-aligned.apk
apksigner sign --ks build/fexzploit.keystore --ks-pass pass:dbroot123 --key-pass pass:dbroot123 --ks-key-alias dbroot --out Fexzploit.apk /tmp/Fexzploit-aligned.apk
```

### Mod menu limits (not tested on hardware)

- No Quest headset or Gorilla Tag fan game was available to test the menu. The APK builds and verifies, and the native ELF files compile, but the injection, GLES rendering, controller input, and IL2CPP calls were not run on a device.
- `dlopen()` from `/data/local/tmp` can be blocked by SELinux on some firmware; if injection fails, try placing `libdbmenu.so` in a path the target app can read.
- The game must export the IL2CPP API symbols. Stripped builds will show `IL2CPP: NOT FOUND` and only show the menu.
- The menu hooks `eglSwapBuffers`; a game that does not call it (or uses Vulkan) will not show the menu.
- Tag All, Long Arms, and Camera Mod are best effort and depend on the game's object/class names. Camera Mod can fight VR head tracking when a position offset is used.
- The mod menu uses the same signing key as `Fexzploit.apk` (`build/fexzploit.keystore`).

## Signatures

- `Fexzploit.apk`: signer `CN=DBroot, OU=Fexzploit, O=DBroot, C=US`; certificate SHA-256 `9041217c1ecde5f2e9d4b76302627c4514dc4c853bedf8f269902280a53fb43c`; APK Signature Scheme v3; `apksigner verify` passes.
- `DBrootModMenu.apk`: same key, v3; `apksigner verify` passes.
- Neither APK is signed with the original Singularity key.
