# Contributing

## Building

| | Minimum | Where it comes from |
|---|---|---|
| CMake | 3.28 | `cmake` |
| Compiler | GCC 13 or Clang 17 | `g++`, C++23 |
| Qt | 6, Widgets | `qt6-base-dev`, `qt6-tools-dev`, `qt6-l10n-tools` |

The ordinary GUI build uses an installed Qt and standard CMake commands; it does not build a Qt SDK or require Python. Python is used for optional developer formatting/coverage tools and the special Windows/TSan SDK recipes. Portable component builds below need no Qt.
FFmpeg configuration lives in cmake/ffmpeg.cmake; miniaudio and test-only GoogleTest are fetched at the versions pinned in cmake/dependencies.cmake.

### Linux

```bash
sudo apt install cmake g++ make git qt6-base-dev qt6-qpa-plugins qt6-tools-dev qt6-l10n-tools qt6-translations-l10n

cmake --preset linux                   # configure into build/
cmake --build --preset linux           # build/bin/wiola-player
ctest --preset linux                   # run the tests
```

Builds are `RelWithDebInfo` unless a type is named. That is deliberate rather than a default: the
decoder feeds a device callback that has to answer within a period, and unoptimized it runs several
times slower than the deadline allows.

`-DENABLE_UNIT_TESTS=OFF` skips the tests and GoogleTest with them. In-source builds are refused,
so configure from the repository root as above.

### Portable components

Configure the component you are changing without preparing player SDKs:

```bash
cmake -S . -B build-components -DWIOLA_COMPONENTS=media -DBUILD_TESTING=OFF
cmake --build build-components
```

Selections are `borrowed_reference`, `quantities`, `shared_callback`, `lifetime`, `media`, `audio`, `playback`, `library`, `library_persistence`, `playlist_commands`, `metadata_edits`, `workspace`, and `playback_service`. Semicolon-separated combinations are accepted; CMake includes their required dependencies automatically. These builds skip Qt, FFmpeg and miniaudio preparation. With tests enabled, selected suites use the pinned GoogleTest dependency (or an installed GTest package). Empty `WIOLA_COMPONENTS` selects the full player.

For example, to test playback without frontend SDKs:

```bash
cmake -S . -B build-playback -DWIOLA_COMPONENTS=playback
cmake --build build-playback --parallel 4
ctest --test-dir build-playback --output-on-failure
```

[Component selection](cmake/components.cmake) defines the supported names and dependency closure. Use `cmake --list-presets` to inspect the ordinary full-player configurations. CMake GUI/IDE users can set the same cache options directly; presets are optional.

### Windows

Cross-compiled from Linux. The result is one executable that needs no DLLs beside it.

```bash
sudo apt install g++-mingw-w64-x86-64-posix
```

The build also needs a Qt built for MinGW-w64, which no distribution packages. Build one once with
`scripts/qt/windows/build.sh`, described in [scripts/README.md](scripts/README.md); it compiles Qt
from source, so expect it to take a while and to want several gigabytes. `QT_MINGW_ROOT` then
points the toolchain file at it and has to be set in the shell that configures:

```bash
scripts/qt/windows/build.sh ~/opt/qt6-mingw-static
export QT_MINGW_ROOT=~/opt/qt6-mingw-static

cmake --preset windows                 # configure into build-win/
cmake --build --preset windows         # build-win/bin/wiola-player.exe
```

The tests are off in this preset: they are built for Windows and the host cannot run them. Run
them under the linux preset instead.

To confirm the executable stands alone, list what it imports. Every name should be a Windows
system library:

```bash
x86_64-w64-mingw32-objdump -p build-win/bin/wiola-player.exe | grep "DLL Name"
```

### Releases

What a published binary is built from, one preset per platform:

```bash
cmake --preset linux-release            # configure into build-release/
cmake --build --preset linux-release    # build-release/bin/wiola-player

cmake --preset windows-release          # configure into build-win-release/
cmake --build --preset windows-release  # build-win-release/bin/wiola-player.exe
```

They differ from the presets above in build type only, `Release` rather than the `RelWithDebInfo`
a plain preset leaves in place, and each has a directory of its own so that neither disturbs the
build you develop in. Unit tests are off in both: nothing is shipped from them, and skipping them
skips fetching GoogleTest.

### When configure fails

`Could not find a package configuration file provided by "Qt6"` means Qt is missing: install
`qt6-base-dev` for the linux preset, or set `QT_MINGW_ROOT` for the windows one.

Choose the compiler before first configuration (`CXX=clang++-18 cmake ...`). When changing a compiler, toolchain, or Qt SDK, use a new build directory or `cmake --fresh` with the desired options; cached settings belong to the previous configuration.

Configuration fetches miniaudio and, when needed, GoogleTest; building the full player also downloads and compiles the pinned FFmpeg source. Those first builds need network access. Portable components configured with `-DBUILD_TESTING=OFF` need no fetched SDKs. Existing dependency sources can be supplied with standard `FETCHCONTENT_SOURCE_DIR_MINIAUDIO` / `FETCHCONTENT_SOURCE_DIR_GOOGLETEST` cache options for offline development.

## Interface translations

Qt-specific localization lives in `src/qt/localization`; the playback engine and catalog data do
not depend on it. Choose **View → Language** to switch immediately. A language change updates
text in the existing views and preserves playback, selection and unsaved editor drafts.

Use the ordinary Qt `Text::tr()` context for presentation text. `Text::bind` and `Text::on_change`
attach explicit rendering callbacks to QObject lifetimes; `Text::make` constructs a text-bound
widget/action. Translate complete sentences with `.arg()` substitutions and Qt numerus arguments.
Mark deferred descriptor labels with `QT_TRANSLATE_NOOP("wiola::gui::Text", "Source text")` and translate
them when displayed. Keep user names, metadata, object names and persisted IDs unchanged.

Add `translations/wiola_<locale>.ts` in that module, with the catalog language set to its Qt/BCP 47
locale code. The menu discovers bundled catalog metadata and uses native language names. Update
catalog sources explicitly, then use Qt Linguist to edit translations. The English catalog keeps
only plural forms; ordinary English text falls back to its C++ source:

```bash
cmake --build build-debug --target wiola_localization_lupdate
cmake --build build-debug --target wiola-player
```

Normal builds compile TS catalogs into embedded QM resources without editing their sources.
Windows cross-builds use the same host Linguist tools and include the catalogs in the executable;
they do not require a new Qt SDK build. CMake discovers those tools from the host installation;
`Qt6LinguistTools_DIR` can select a nonstandard host-tools package. Portable component builds need
neither Linguist nor translations. The localization tests validate completeness, placeholders,
Russian/English plurals, preference failures and live state retention.

## Source file headers

Every first-party C/C++ source and header file, including tests, must carry the complete GPL notice
in its file header. Copyright-only or otherwise abbreviated headers are not accepted. Use ASCII for
the copyright line: `@copyright (c) 2026, <vokerlee@gmail.com>`. Copy this block verbatim after the
`@copyright` line:

```cpp
 *
 * Wiola is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Wiola is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Wiola. If not, see <http://www.gnu.org/licenses/>.
```

## Formatting

Use the maintained command so developer, hook and CI checks select inputs and invoke the same pinned tools.

```bash
pip install -r requirements.txt

python3 -m scripts.formatting format cpp
python3 -m scripts.formatting format cmake
python3 -m scripts.formatting format all --check
python3 -m scripts.formatting format cpp --check --files src/qt/main.cpp
python3 -m scripts.formatting install-hooks
```

Default selection includes existing tracked files. `--files` selects only explicit tracked paths relative to the worktree root. Missing tools and formatter failures fail the hook as well as CI; installation preserves regular custom hook files. The hook checks working-tree files, not separately staged partial-file contents.

`.clang-format` and `.gersemirc` decide style; requirements.txt pins the tool versions. Keep these facts in their owning files. [The formatting component](scripts/formatting/README.md) explains selection and hook invariants.

### Logical blocks and include order

Use a blank line between logical steps in every language: preparing values, performing an
operation, checking its result, and starting another operation. Keep related assignments,
arguments and assertions together. In tests, each action and its assertions form a readable
paragraph. Separate fixture construction, selection/restoration, event wiring and cleanup.
Do not compress an entire test or constructor into one uninterrupted block, and do not put
an empty line between every statement. Short getters and closely related declarations may
stay together. Follow the language's spacing rules between definitions.

For example:

```cpp
browser.restore_browser_state(saved);
browser.table().finish_browser_restore();
EXPECT_TRUE(button->isEnabled());
EXPECT_TRUE(context_edit->isEnabled());

button->click();
EXPECT_EQ(edits, 1);

context_edit->trigger();
EXPECT_EQ(edits, 2);
```

Keep a blank line before and after `#pragma once`, except at the beginning or end of a file.
Group C/C++ includes in this order, with a blank line between groups:

1. Local headers included with quotes.
2. Project headers, including public `wiola/` headers and internal/test components.
3. External libraries, such as Qt, GoogleTest, FFmpeg and miniaudio.
4. System and C/C++ standard-library headers.

Sort within each group. Keep conditional includes within their preprocessor conditions.
Qt headers that hide C++23 collaborators from MOC keep those project includes inside their
existing `Q_MOC_RUN` guard; include order must not act as an implicit parser workaround.
The existing `python3 -m scripts.formatting format cpp` command applies the pragma spacing
and the include groups; `--check` and the existing hook/CI command enforce them. The group
categories live in `.clang-format`. Logical paragraphs require author and reviewer judgment;
the formatter preserves their blank lines.

## Coverage

Use the instrumented CMake preset and LLVM tools matching its Clang version:

```bash
CXX=clang++-18 cmake --preset linux-coverage
QT_QPA_PLATFORM=offscreen cmake --build --preset linux-coverage --target coverage --parallel 4
```

The target builds the instrumented code and tests, then runs CTest with a fresh profile directory and invokes `llvm-profdata` and `llvm-cov`. Reports are generated build artifacts: `summary.txt`, LLVM's `summary.json`, `coverage.lcov`, `metrics.md`, and `html/index.html`. The compact summary distinguishes full and focused scopes and reports lines, functions and branches separately; HTML shows branch counts beside source lines. CMake passes all instrumented object files directly to LLVM, including unexecuted production code; no synthetic executable or target-name list is needed. No owner registry, file-movement table, stored coverage floor or Python test-coverage framework is required.

For a focused report, build the affected instrumented test targets and pass `--target TARGET...`. Only their tests and executable mappings are used; this report describes that selected scope. `--source` chooses the source directory and `--exclude` passes a filename expression to LLVM. The example excludes colocated tests from the production report.

Coverage thresholds belong to CI. The current workflow uses the ordinary `diff-cover` command to require full coverage of changed measured production lines in pull requests. Aggregate coverage remains visible in LLVM's reports; this is not a claim of full repository coverage.

```bash
diff-cover build-coverage/coverage/coverage.lcov --compare-branch origin/main --fail-under=100
```

## Performance measurements

Benchmarks are optional native C++ programs owned beside the corresponding subsystem tests:

```bash
cmake -S . -B build-performance -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DWIOLA_BUILD_BENCHMARKS=ON
cmake --build build-performance --target benchmarks --parallel 4
```

The aggregate target builds the selected benchmarks, then runs them sequentially to avoid mutual contention. Full builds measure configured audio processing, recursive scans of 1,000/10,000 files, and playlist projection at 1,000/10,000/100,000 rows. Component builds expose only their available measurements; for example `-DWIOLA_COMPONENTS=audio` needs no Qt or fetched SDKs. Raw records are JSON lines on standard output. Scan fixture creation is outside the reported interval; repeated trials retain normal filesystem cache effects. Processing measurements exclude initial stage preparation and include a checksum to retain the work.

The manual **Performance measurements** Actions workflow records the commit, compiler/machine context and `/usr/bin/time` reports for a fresh player build, no-op build and one-entry-point rebuild. FFmpeg is prepared before timing compilation and compiler caching is disabled. Its artifact includes benchmark output. Compare equivalent machines, compilers and configurations; timing results have no CI pass/fail threshold. Ordinary tests enforce correctness and allocation invariants separately. The configured built-in processing chain is exercised with all current-thread allocations rejected after preparation in Debug/ASan; TSan runs its normal processing assertions with its own allocator.

## Commit names

```
area: what the commit does (#PR)
```

`area` is where the change lives, lower case, followed by a colon. The ones in use:

```
cmake  codec  engine  cli  audio  utils  lockfree  core
tests  scripts  docs  formatting  gitignore  ci  readme
```

Lower case after the colon, no full stop, and say what the commit does rather than what was
wrong. The pull request number closes the line.

```
codec: support seeking for format files while decoding (#43)
audio: add states enum for device (#60)
lockfree: implement clear method for SPSC ring-buffer (#47)
cmake: decrease CXX standard 26->23 (#51)
```

One logical change per commit, and every commit builds and passes the tests on its own. A bisect
that lands on a broken commit costs more than a large one ever saves.
