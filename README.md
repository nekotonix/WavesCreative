# WavesCreative

Crossout Creative main DLL to work. This branch used in shodka on 2.17

# Building

## Visual Studio
Open `CreativeWaves2.sln` and build **Release | x64**.

## Without Visual Studio (MinGW-w64 / GCC)
A `Makefile` is provided. Use an MSYS2 **mingw64** shell (or any mingw-w64
toolchain on PATH):

```sh
pacman -S mingw-w64-x86_64-toolchain make   # one-time, in MSYS2
make                                        # produces CreativeWaves.dll (x64)
```

Prerequisites:
1. **Video** — put your clip at `assets/trigger.mp4` (it is embedded via
   `video.rc`; the build fails without it).
2. **libcurl (x64, mingw)** — the only third-party dependency. Put its import
   library in `./lib` (default), then:
   - DLL build (default): needs `lib/libcurl.dll.a` + `libcurl.dll` at runtime.
   - Static build: `make STATIC_CURL=1` and provide `lib/libcurl.a` (+ its deps).
   Override the folder with `make CURL_LIBDIR=/path/to/lib`.

Notes:
- Lua/zlib are **not** linked — the game's Lua is hooked by pattern, not called.
- `CreativeWaves.rc` (version info) is skipped by default because it relies on
  the MSVC `winres.h`. Enable it with `make WITH_VERSIONINFO=1` if your toolchain
  has that header.
- Media Foundation's `MFPCreateMediaPlayer` is loaded at runtime, so no MF
  import library is required.