# Build PLEROMA on Windows

Use x64 Visual Studio Developer PowerShell with MSVC, the Windows SDK, CMake 3.24 or newer, and Ninja. Extract `pleroma-dependency-source.zip` from the release and follow its README to build the static Qt 6.12.1 SDK. Use the SDK path and the stb headers supplied with this repository.

```powershell
$qt = 'C:/path/to/static-qt-sdk'
$stb = (Resolve-Path -LiteralPath 'third_party/stb').Path
cmake -S sources/FERRUM/COMPLETE/pleroma -B build/onefile -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded `
  -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF `
  -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DQt6_DIR=$qt/lib/cmake/Qt6" `
  "-DARMISTICE_STB_INCLUDE_DIR=$stb" `
  -DPLEROMA_STATIC=ON `
  -DARMISTICE_PORTABLE_DEFAULT=ON `
  -DARMISTICE_CORE_RESOURCE_PROFILE=EXTERNAL `
  -DARMISTICE_CANONICAL_PATH_FALLBACK=OFF `
  -DARMISTICE_PUBLISH_ARTIFACTS=OFF `
  -DARMISTICE_PUBLIC_BUILD_PATHS=ON `
  -DARMISTICE_MIND=OFF `
  -DARMISTICE_DIFFUSION=OFF `
  -DBUILD_TESTING=ON
cmake --build build/onefile
ctest --test-dir build/onefile --output-on-failure --no-tests=error
```

The static build creates `build/onefile/pleroma.exe`. The EXTERNAL profile bundles the application’s UI assets and uses portable storage for settings and default exports.

## Windows CI checks

GitHub Actions builds with x64 MSVC and the shared Qt 6.8.3 SDK with Qt SVG
and Qt Image Formats, then runs every registered CTest test. The static
Qt 6.12.1 procedure above covers the one-file release profile.

To match CI locally, point `$qt` at the shared SDK, use `build/ci` throughout,
set `-DPLEROMA_STATIC=OFF` and omit `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`.
Add `$qt/bin` to `PATH` before running `ctest`.

## Desktop fonts and testing

The executable includes Inter, Cinzel Bold and JetBrains Mono Regular. Their SIL Open Font License notices are in [the font directory](sources/FERRUM/CORE/resources/fonts). The Windows icon is embedded in the executable. Keep `ARMISTICE_QA_HOOKS=OFF` for distribution. Local developers can enable it for automated captures and interaction tests.
