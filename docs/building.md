# Building WealthTracker

The checked-in presets target macOS arm64. Run commands from the repository
root. Linux requires a manually supplied Qt/compiler toolchain and has no
supported credential backend for stored-token connections.
The separate [Android build script](../android/README.md) produces an ARM64 APK on macOS.

These instructions follow [CMake presets](../CMakePresets.json), the
[Conan recipe](../conanfile.py), and the scripts under `scripts/`.
Qt 6.12 requires Xcode 16 or newer and macOS 14.4 or newer. The runtime
minimum of a particular package also depends on the deployment targets of the
app and its packaged dependencies.

## Toolchain

On macOS, the bootstrap script installs pinned CMake, Ninja, Conan, and the
official Qt SDK under the ignored `build/` directory:

```sh
./scripts/bootstrap.sh &&
. build/tooling/bin/activate
```

Bootstrap reuses an existing complete Qt 6.12.1 SDK. A fresh installation
downloads archives over HTTPS and checks them against the SHA-256 digests in
`scripts/qt-macos-sha256.json` before extraction. No connection to
`download.qt.io` is needed. Downloads are cached under `build/qt-downloads`;
cached files are hash-checked before reuse.

Bootstrap must exit successfully before continuing. Installing Conan and CMake
alone does not install Qt. If configuration reports a missing Qt SDK, rerun
`./scripts/bootstrap.sh` and resolve its download error first; the expected
configuration file is `build/qt/6.12.1/macos/lib/cmake/Qt6/Qt6Config.cmake`.

Keep that environment active during Conan installation. Dependency recipes
invoke CMake and Ninja by name. Install Homebrew `llvm@22` for the compiler and
matching `clang-scan-deps` used by the macOS build and CI.

On macOS, the script selects Python 3.9 or newer backed by OpenSSL 1.1.1 or
newer. Apple's Command Line Tools Python uses an unsupported LibreSSL runtime.
If no supported Python is found, install a current Python and select it
explicitly:

```sh
brew install python@3.13 &&
WT_BOOTSTRAP_PYTHON=/opt/homebrew/opt/python@3.13/bin/python3.13 \
  ./scripts/bootstrap.sh
```

Qt downloads use a TLS-valid HTTPS mirror because `download.qt.io` is not
reachable from every network. Override it when necessary without disabling TLS:

```sh
WT_QT_MIRROR=https://mirror.netcologne.de/qtproject/ ./scripts/bootstrap.sh
```

## Debug build on macOS

```sh
conan install . \
  --profile:host=conan/profiles/macos-arm64 \
  --profile:build=conan/profiles/macos-arm64 \
  --build=missing -s:h build_type=Debug \
  -of build/macos-debug &&
WEALTHTRACKER_LLVM_ROOT="$(brew --prefix llvm@22)" ./scripts/configure.sh macos-debug &&
cmake --build --preset macos-debug &&
ctest --preset macos-debug --output-on-failure &&
cmake --build --preset macos-debug --target wealthtracker_qmllint &&
node --check scripts/zen_plugin_host.mjs
```

Run the application with:

```sh
./build/macos-debug/WealthTracker.app/Contents/MacOS/WealthTracker
```

Node.js is optional for running the app, but the `node --check` verification
command requires it. The native macOS WebView lifecycle test requires access
to a desktop display; a headless or restricted session may abort with
`Cannot create window: no screens available`.

Rerun `conan install` after dependency or shared-library option changes before
reconfiguring. An old static-OpenSSL dependency graph cannot satisfy the current
TLS runtime installation rules.

## Sanitizers

For an already configured local Clang build, run
`cmake --preset macos-debug -DENABLE_SANITIZERS=ON`, then rebuild and run the full
test suite. Pass the option to CMake directly; `scripts/configure.sh` only reads
the preset argument. Sanitizers are off by default.

## TLS runtime

OpenSSL 3.6.5 is a direct, lockfile-pinned shared dependency. The executable
initializes and selects Qt's OpenSSL backend, so installation does not depend
on Homebrew or Qt's native Secure Transport backend. The package must include
both OpenSSL libraries and Qt's OpenSSL TLS plugin. Certificate and hostname
verification remain enabled. See [Qt's TLS packaging guidance](https://doc.qt.io/qt-6/ssl.html).

## Release packages

For macOS, with project tooling activated:

```sh
conan install . \
  --profile:host=conan/profiles/macos-arm64 \
  --profile:build=conan/profiles/macos-arm64 \
  --build=missing -s:h build_type=Release \
  -of build/macos-release &&
WEALTHTRACKER_LLVM_ROOT="$(brew --prefix llvm@22)" ./scripts/configure.sh macos-release &&
cmake --build --preset macos-release &&
ctest --preset macos-release --output-on-failure &&
cmake --build --preset macos-release --target wealthtracker_qmllint &&
cmake --build --preset macos-release --target package
```

CPack writes the DMG under `build/macos-release`. The install step runs Qt's
QML deployment script and stages OpenSSL, the project license, third-party
notices, the Conan lockfile, and Qt SPDX files when present in the SDK. To inspect
an installed tree separately, use:

```sh
cmake --install build/macos-release --prefix build/stage/macos-release
```

No signing, notarization, or release-publishing automation is configured.

## Dependency license verification

CI checks the resolved Conan host dependency graph, including transitive runtime
dependencies, using `scripts/check_runtime_licenses.py`. GPL/AGPL-only expressions
are rejected; LGPL is distinguished from GPL, and build-context/test-only tools
are excluded from this runtime check. Missing or malformed license metadata
fails for review. Qt is installed outside Conan: this gate does not validate
Qt module licenses or replace review of the distributed Qt notices/SPDX files.
