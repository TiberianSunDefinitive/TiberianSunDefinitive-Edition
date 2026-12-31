# Building OpenTS

> [!IMPORTANT]
> OpenTS supports Visual Studio 2022 x64 Debug and Release builds. Both were
> verified from a fresh CMake configuration. A successful build does not
> verify runtime behavior.

## Supported target

| Component | Requirement |
| --- | --- |
| Host and architecture | Windows, 64-bit (`x64`) target |
| Processor | SSE2, so a Pentium 4 or Athlon 64 onward |
| Generator and compiler | Visual Studio 2022 MSVC 19.30 or newer |
| Windows SDK | A Visual Studio-installed Windows SDK |
| CMake | 3.23 or newer |
| C++ language level | C++20 |
| Configurations | Debug and Release |

Other generators, compilers, architectures, and configurations are currently
unsupported. A 32-bit (`-A Win32`) configuration still builds, but a 32-bit
and a 64-bit build refuse to play each other, and a 64-bit save does not load
in a 32-bit build.

Install Visual Studio 2022 with the **Desktop development with C++** workload,
a Windows SDK, and CMake 3.23 or newer. Git for Windows is needed to clone the
repository and initialize its dependencies, but not to compile a complete
source tree.

## Dependencies

The renderer uses [bgfx](https://github.com/bkaradzic/bgfx), vendored through
`thirdparty/bgfx.cmake` at a tested tag. That submodule contains bgfx, bx, and
bimg as nested submodules, so initialize it recursively:

```powershell
git submodule update --init --recursive
```

For a fresh clone, use `git clone --recurse-submodules`. Configuration stops
with instructions if the submodule is missing. Update the pinned tag in a
separate change.

The engine also links the `OpenTSModernization` library, compiled from the
`src/` and `include/` folders under `OPENTS_MODERNIZATION_DIR`. The first of these that has a `src` folder is used:
an explicit `-DOPENTS_MODERNIZATION_DIR=<path>`, `$SUN_DEV_DIR/modernization` when that environment variable is set,
a `modernization` folder inside the repository root (the published layout), the `modernization` folder beside the
checkout (`../modernization`, or `../../modernization` from a worktree), else `c:/Westwood/SUN/modernization`.
Configuration stops if that folder has no
sources. `-DOPENTS_MODERNIZATION_FROM_SOURCE=OFF` links its prebuilt
`lib/OpenTSModernization.lib` instead, which exists only for Win32.

Compression uses [LZO](https://www.oberhumer.com/opensource/lzo/) 2.10,
vendored under `thirdparty/lzo` and built by `thirdparty/CMakeLists.txt`.
Upstream publishes releases as a tarball rather than through a repository, so
this copy is checked in instead of pinned as a submodule. It holds only the
LZO1X-1 sources the engine calls; take a later release by extracting it over
the files already there, in a separate change.

Direct links between players use three small libraries, each vendored as the few files needed and built by
`thirdparty/CMakeLists.txt`: [Monocypher](https://monocypher.org/) 4.0.3 for keys and encryption,
[libsecp256k1](https://github.com/bitcoin-core/secp256k1) 0.8.0 for the signatures of notes on public servers (x64
only), and the XML readers of [miniupnpc](https://github.com/miniupnp/miniupnp) 2.3.5. `tools/p2pcheck` builds the
connection check; its test and `p2pwebsocket` run only where Node is installed.

The [Epic developer trials](../tools/epicrelay/README.md) use separate helpers for Private Play
and the online commander record. Build and install either helper independently. The game and its
offline tests build without the Epic SDK. The normal build and release packages omit both helpers.
The `commander` test exercises the profile binding and sync logic with a simulated service.
The `epicpipe` and `epicprofilepipe` tests use local test executables that belong only in the test fixture.

## Configure and build

Run these commands from the repository root in PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
cmake --build build --config Release
```

CMake normally finds Visual Studio through the Visual Studio Installer. For an
unregistered installation, set `CMAKE_GENERATOR_INSTANCE` to its directory and
product version.

The solution contains only Debug and Release. Builds write the engine executable
under `build/bin/<configuration>/` with its runtime name and copy these runtime
files to `TS_RUN_DIR`, which defaults to `Run/`:

| Configuration | Runtime files |
| --- | --- |
| Debug | `GameD.exe`, `GameD.pdb`, `GameD.map`, `Language.dll` |
| Release | `Game.exe`, `Game.pdb`, `Game.map`, `Language.dll` |

`Language.dll` has the same name in both configurations, so the most recently
built configuration replaces the previous copy in `Run/`. Compiler and linker
intermediates stay in the selected build directory. The executable loads only a
`Language.dll` built for its own architecture, so a 64-bit `Game.exe` needs the
64-bit library beside it.

## Experimental clang-cl cross-build

An unsupported Linux cross-build is available for compiler-portability work. It
uses native `clang-cl`, LLD, and LLVM library and resource tools with the
MSVC headers and libraries. It does not expand the supported build matrix or
establish runtime behavior.

The reconstructed codebase may still contain undefined behavior that the
supported MSVC build happens not to expose. A successful clang-cl build may
therefore run incorrectly or fail at runtime; validate any result separately.

Provide a directory containing a Visual Studio layout and Windows SDK. The
cross-build uses the layout's default MSVC toolset and newest complete SDK.
Configure a single-configuration Ninja build:

```bash
cmake -S . -B build/clang-cl -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/clang-cl-msvc.cmake \
  -DOPENTS_MSVC_ROOT=/path/to/msvc
cmake --build build/clang-cl
```

The toolchain requires `clang-cl`, `lld-link`, `llvm-lib`, `llvm-mt`, and
`llvm-rc` on `PATH`. It exports `compile_commands.json`; one configuration in
`.vscode/c_cpp_properties.clang.example.json` reads that file for IntelliSense.

## Build from Visual Studio Code

With the recommended extensions installed, the repository provides:

- CMake Tools settings;
- a configure task, a configuration picker, and hidden per-configuration tasks
  used by the launch configurations;
- launch and attach configurations;
- Test Explorer integration.

Standard VS Code shortcuts such as `Ctrl+Shift+B`, `F5`, and `Ctrl+F5` work as
usual.

## Build identity

The top-level `CMakeLists.txt` declares the project version in
`project(OpenTS VERSION ...)`. Since `project()` accepts only numbers, any
SemVer prerelease label goes in `OPENTS_VERSION_PRERELEASE`. Both values must
match the development entry in the manual's release registry;
`python manual/tools/manage.py check` verifies this.

Each build writes two generated headers from that version and the repository
state:

| Header | Contents |
| --- | --- |
| `opents_version.h` | The version components, the version string, a prerelease flag, and the packed version number |
| `opents_build.h` | The commit, branch, commit date, whether tracked files were modified, and the version as it is displayed |

Releases are numbered by date, `YY.MM.patch`: `26.11.0` is the first release of
November 2026, a later release in that month raises the patch, and the first
release of a new month is `YY.MM.0`. Releases up to 0.2.41 used `0.2.x` numbers.
The packed version stores the year, month, and patch components in one byte
each. Network peers reject a different number. Builds within one release
cycle, including prereleases, share it, but their replays and network sessions
may still be incompatible.

Saves do not use the release number. The save format stamp is a counter of its
own (`code/savestamps.h`) that grows by one when the saved layout changes. Every
stamp ever issued keeps its value, and a save carrying any listed stamp loads.
The network identity (`Network_Build_Id`) is the packed release number, the low
seven bits of the newest save stamp, and a top bit set on 64-bit builds, so a
build whose saved layout differs does not join a match with another.

The version resources in `Game.exe` and `Language.dll`, the title screen,
version dialog, crash report, and debug log banner all read these headers. A
normal build shows the version and commit, such as `0.1.0 (ab12cd3)`, plus a
marker when tracked files are modified. The commit identifies the build for
diagnostics; it is not a save or network compatibility stamp. An official
build configured with `-DOPENTS_OFFICIAL_BUILD=ON` shows only its declared
version.

`opents_version.h` changes only with the version, so an ordinary commit does not
rebuild code that reads only that header. `opents_build.h` is checked on every
build, so a new commit appears without reconfiguring; an unchanged header is
not rewritten.

A tag or pull-request build uses a detached checkout with no branch. Its stamp
uses a ref that points to the commit, preferring a tag, so a pull-request CI
build names the pull request instead of `HEAD`.

Git is optional at build time once the complete source tree is present. Without
Git or repository metadata, the build records the commit as `unknown` and shows
the version without one.

## Continuous integration

The `Engine` workflow runs for ready pull requests and pushes to `main` when
their changed paths match its engine and build filters. Draft pull requests do
not build until marked ready; the workflow then builds their current commit.

`Engine nightly` runs daily. A scheduled run cancels itself when the newest
commit is at least 25 hours old; manually started runs always build. This keeps
the latest successful scheduled run attached to downloadable artifacts.

Both use the reusable `Engine build` workflow. On a Windows runner with Visual
Studio 2022, it configures and builds x64 Debug and Release with the commands
above, runs CTest, and uploads each configuration's executable, language
library, symbol file, and license notices. Artifact names contain the
configuration and short commit. Linker maps are omitted because the symbol
files are sufficient.
After a successful pull-request build, `Engine build comment` maintains one
pull-request comment with direct nightly.link downloads.

Publishing a GitHub release runs `Engine release`. It builds the release commit
with `-DOPENTS_OFFICIAL_BUILD=ON`, packages `Game.exe`, `Language.dll`,
`Game.pdb`, and the project and third-party license notices in a zip named
after the release tag, and attaches it to the release. It also appends notes
generated from the manual's change records by
`python manual/tools/manage.py release-notes`. See
[Maintaining](../manual/MAINTAINING.md) for the full release procedure.

CI redirects `TS_RUN_DIR` to an empty directory, keeping uploaded artifacts
free of unrelated runtime files.

## Verification boundary

The supported matrix was verified on November 21, 2026 with CMake 4.4.3, Visual
Studio 2022 Build Tools 17.14.39, MSVC 19.44.35228, and Windows SDK 10.0.26100.
Fresh x64 Debug and Release builds completed successfully, as did a Win32
Release build. The builds retain inherited MSVC warnings; warnings are not
treated as errors, but contributions should not add new warnings. Casts that
truncate a pointer to a smaller integer or widen one from it (C4311, C4312,
C4302) are errors.

This verifies only that the supported toolchain compiles, links, and produces
the listed files. Runtime behavior requires separate play testing.

The repository contains no maps, movies, audio, or other original game assets.
Keep legally obtained runtime data local and outside version control. The
repository safety rules are in [CONTRIBUTING.md](../CONTRIBUTING.md).
