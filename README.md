# DBroot by casefir

A modified build of Singularity for Meta Quest 3 and Quest 3S. It adds root support for Horizon OS 2.10 with Lantern and Fexz branding.

## Files

- `Singularity.apk` — original, unmodified APK (v1.0.12, version code 66).
- `Singularity-Fexz.apk` — modified, aligned, and signed APK.
- `Singularity-Fexz.apk.idsig` — signature file made by `apksigner`. Not needed for install.

## Install

1. Uninstall the old Singularity app from the headset. This APK uses a new signing key, so Android will not install it over the old app.
2. Install `Singularity-Fexz.apk` with `adb install` or SideQuest.
3. Uninstalling the old app removes its saved data and settings.

The app label and main title are **DBroot by casefir**. The package ID is still `com.lumi.singularity`. The version is still 1.0.12 (code 66).

## Root support

Root uses Lantern (CVE-2026-98260) for Quest 3 and Quest 3S on Horizon OS 2.10.

Supported builds:

- Quest 3: `53145330026600520` and `53145330033300520`.
- Quest 3S: `4183210006000610` through `4183210021300610`.

The kernel must match the Lantern binaries:

- Quest 3: `5.10.252-g6deb404545b9`
- Quest 3S: `5.10.252-g5f77d6a0d7d3`

Other kernels return `KERNEL_MISMATCH`.

Newer patched builds, such as Quest 3 `53145330034700520` and Quest 3S `4183210022500610`, are not rootable with this APK. The app shows "Patched on this firmware" on those builds. There is no public exploit for them.

The app stages the Lantern files to `/data/local/tmp`, runs the session with the `timer caps` helper, and starts a root shell with runtime Magisk and `su`. After a successful session, it applies the staged boot animation.

## Fexz branding

- **Boot animation:** new `Fexz` option built from `assets/bootanimation/fexz.glb` (purple and cyan "FEXZ" 3D text). It is the default choice.
- **Fexz card:** a new row says "Newer Exploits made by Fexz" with the subtitle "Tap to open stripes.lol/fexz". Tapping it opens `https://stripes.lol/fexz`.
- **App name:** changed from Singularity to DBroot by casefir in the app label and main header.

The boot animation is applied after the exploit flow succeeds. It does not install itself just by opening the app.

## Build and signature

Built with apktool 2.11.1, zipaligned, and signed with a local key.

- APK signing uses the v3 scheme only. `apksigner verify` reports that it verifies.
- This APK is not signed with the original Singularity key.

## Limits and untested parts

- No test was done on a Quest headset. Rooting, the Fexz 3D boot animation, and the link tap are not verified on hardware.
- The GLB file was checked only for valid GLB structure, not rendered on Quest.
- The root flow needs a vulnerable firmware build and a matching kernel. Patched firmware is not supported.
- The ID kept the package name `com.lumi.singularity` to avoid breaking app internals.
