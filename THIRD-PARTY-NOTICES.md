# Third-party notices

The Windows setup (`EverybodysTennisRecomp-Setup-<version>.exe`) bundles the components below. The license
texts are installed in the `licenses` folder next to the game.

| Component | Used for | License |
|---|---|---|
| [FFmpeg](https://ffmpeg.org/) 8.1 (`avcodec`, `avutil`, `swresample`), LGPL shared build from [BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds) | Decoding the game's ATRAC3/ATRAC3plus music and H.264 videos at runtime | LGPL 2.1 or later (`licenses/FFmpeg-LGPL.txt`). The DLLs are unmodified and loaded dynamically; you may replace them with your own build of the same version. The source code is available from ffmpeg.org and the build scripts from the BtbN repository. |
| [LLVM / Clang / LLD](https://llvm.org/) 22 and the [mingw-w64](https://www.mingw-w64.org/) headers and libraries, as packaged by [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | Compiling the translated game code on your PC during setup (removed afterwards) | Apache 2.0 with LLVM exceptions; mingw-w64: ZPL, public domain and other permissive licenses (`licenses/LLVM-and-llvm-mingw.txt`) |
| [CPython](https://www.python.org/) 3.12 (build from [python-build-standalone](https://github.com/astral-sh/python-build-standalone)), including `vcruntime140.dll` | Running the recompiler (`tools/recomp.py`) during setup (removed afterwards) | PSF License 2 (`licenses/Python.txt`); the Microsoft Visual C++ runtime DLLs are redistributed as part of CPython |
| [KTX-Software](https://github.com/KhronosGroup/KTX-Software) (`ktx.dll`, Khronos) | Reading the user's own texture packs (Windows) | Apache 2.0; parts under other licenses, listed in `licenses/KTX-Software.html`. The DLL is unmodified and loaded only when a pack is present |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) (Khronos) | Compiling the Vulkan renderer (source only, in `runtime/vk/include`) | Apache 2.0 |

The Android app (`EverybodysTennisRecomp-<version>.apk`, also inside the setup) contains the components below. The license texts are in the app
under *General → Licenses* and in `android/licenses`.

| Component | Used for | License |
|---|---|---|
| FFmpeg 8.1 for Android (`avcodec`, `avutil`, `swresample`; build by [bytedeco](https://github.com/bytedeco/javacpp-presets)) | Music and videos in the app | LGPL 3 or later (`FFmpeg-LGPL-3.0.txt`, with `GPL-3.0.txt`, which it refers to). The libraries are unmodified and loaded dynamically; you may replace them in the APK and sign it again. The source code is available from ffmpeg.org and the build scripts from the bytedeco repository |
| Compiler runtime (compiler-rt) of the [Android NDK](https://developer.android.com/ndk) | Part of the compiled app | Apache 2.0 with LLVM exceptions (`Apache-2.0-and-LLVM.txt`) |
| [KTX-Software](https://github.com/KhronosGroup/KTX-Software) 4.4.2 for Android (`libktx.so`, Khronos) | Reading the user's own texture packs | Apache 2.0; parts under other licenses, listed in `KTX-Software.html`. Debug symbols removed, otherwise unmodified; loaded only when a pack is present |
| [AndroidX, Jetpack Compose, Material 3](https://developer.android.com/jetpack), [Kotlin](https://kotlinlang.org/) | The app's start screen | Apache 2.0 (text in `Apache-2.0-and-LLVM.txt`) |

Not bundled, used if present:
- The PSP firmware fonts (`ltn8.pgf` …) of a local [PPSSPP](https://www.ppsspp.org/) installation are copied
  into `data\font` by the setup. Without them the game's menus use Windows' Segoe UI.

## Knowledge

The PSP file and encryption formats used by the setup and the runtime (ISO 9660, PARAM.SFO, the encrypted
`EBOOT.BIN` container, KIRK command 1, the savedata encryption) are implemented from public documentation by
the PSP homebrew and emulation community, in particular the [PPSSPP](https://github.com/hrydgard/ppsspp)
project's descriptions of these formats. No PPSSPP code is included.
The checksums in `runtime/xxhash.inc` follow the published description of xxHash by Yann Collet; the code is our own.

## Trademarks

"Everybody's Tennis", "PSP" and "PlayStation" are trademarks of Sony Interactive Entertainment. This
project is not affiliated with or endorsed by Sony Interactive Entertainment.
