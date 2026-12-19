# Contributing to Modbus-Tools

Engineering workflows, build setup, testing, CI gates, and architectural invariants for `Modbus-Tools`.

---

## Contribution Workflow

1. **Issue First**: Open a GitHub Issue before large architectural changes, new protocol features, or major refactorings.
2. **Atomic Pull Requests**: Each pull request targets a single logical change, keeping refactorings separate from features and bug fixes.
3. **Commit Messages & DCO**: Follow [Conventional Commits](https://www.conventionalcommits.org/) with a DCO sign-off (`-s`):
   ```bash
   git commit -s -m "feat(modbus): add support for custom parity validation"
   ```

---

## Toolchain Requirements

- **C++ Standard**: C++20
- **Qt**: Qt 6.6+ (`Core`, `Concurrent`, `Network`, `SerialPort`, `Svg`, `Widgets`, `LinguistTools`, `Test`; CI currently builds with Qt 6.10.3)
- **CMake**: 3.25+
- **Compilers**: MSVC 2022 (Windows), GCC 11+ / Clang 16+ (Linux)
- **macOS**: Best-effort. AppleClang 15+ is compile-checked in CI only; no prebuilt packages or runtime validation.
- **Code Hygiene**: `clang-format` 20.1.8 (the version CI pins; output differs across major versions), `clang-tidy` 17+

---

## Environment Setup & Building

Clone with recursive submodules (for third-party dependencies such as `spdlog`):

```bash
git clone --recursive https://github.com/mingyucheng692/Modbus-Tools.git
cd Modbus-Tools

# If previously cloned without --recursive, or after pulling commits with submodule changes:
git submodule update --init --recursive
```

### Specifying Qt Location
If Qt is not registered in your system `PATH`, supply `CMAKE_PREFIX_PATH`:

```bash
# Windows (PowerShell)
$env:CMAKE_PREFIX_PATH = "C:\Qt\6.6.3\msvc2022_64"

# Linux (bash)
export CMAKE_PREFIX_PATH=/opt/Qt/6.6.3/gcc_64
```

### Development Build (Application + Tests)

Single-config generators (`Ninja`):

```bash
cmake -S . -B build -G Ninja -DMODBUS_TOOLS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Multi-config generators (`Visual Studio 17 2022`):

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -DMODBUS_TOOLS_BUILD_TESTS=ON
cmake --build build --config Release --parallel
```

### Production Release Bundle

Single-config generators (`Ninja`, Linux/macOS):

```bash
cmake -S . -B build_release -G Ninja -DMODBUS_TOOLS_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build_release --target release_bundle --parallel
```

> [!NOTE]
> **Windows Single-Config Release Gate**: Windows `Release` configures require a non-empty `MODBUS_TOOLS_UPDATER_SHA256` (enforced by `CMakeLists.txt`). Use the two-stage flow mirrored in `.github/workflows/release.yml`: build `updater` first, compute its SHA256 hex digest, reconfigure with `-DMODBUS_TOOLS_UPDATER_SHA256=<hash>`, then build `release_bundle`.

Multi-config generators (`Visual Studio 17 2022`):

```bash
cmake -S . -B build_release -G "Visual Studio 17 2022" -DMODBUS_TOOLS_BUILD_TESTS=OFF
cmake --build build_release --config Release --target release_bundle --parallel
```

---

## Testing & Verification

### Running the Test Suite via CTest

Execute all registered suites with failure diagnostics:

```bash
# Single-config (Ninja)
ctest --test-dir build --output-on-failure

# Multi-config (Visual Studio)
ctest --test-dir build -C Release --output-on-failure
```

Tests are registered per GoogleTest case (`Suite.Test`), so filter by suite name. List them with `-N`:

```bash
ctest --test-dir build -C Release -N
ctest --test-dir build -C Release -R "^RetryStrategy\." --output-on-failure
```

### Direct GoogleTest Invocation

Test executables (`test_core_logic`, `test_qt_core`, `test_ui_widgets`, `test_integration`, `test_modbus_fuzz`) are emitted in `build/app/` and accept standard GoogleTest flags:

```bash
# Single-config generators (Linux GCC / Windows Ninja):
./build/app/test_core_logic --gtest_filter=RetryStrategy.*

# Multi-config generators (Windows Visual Studio):
.\build\app\Release\test_core_logic.exe --gtest_filter=RetryStrategy.*
```

> [!NOTE]
> **Windows DLL Path**: Running `ctest` or test binaries on Windows requires Qt's `bin` directory (e.g., `C:\Qt\6.x.x\msvc2022_64\bin`) in `PATH`; otherwise processes exit with `0xc0000135` (`STATUS_DLL_NOT_FOUND`).

---

## Static Analysis & Code Formatting

CI runs `clang-tidy` with warnings as errors and checks `clang-format` on lines changed by a pull request.

### Formatting
`.clang-format` defines the target style. The existing tree is not uniformly formatted; checks apply only to added or modified lines, excluding unrelated reformatting.

```bash
# Check the lines changed relative to main (same script CI runs; requires bash):
bash scripts/check-format-diff.sh origin/main

# Reformat only your changed lines (git-clang-format ships with LLVM/clang-format packages):
git clang-format origin/main
```

### Clang-Tidy Analysis
Mirror the CI job: Linux, `RelWithDebInfo`, and the `core` and `infra` targets.

```bash
cmake -S . -B build_tidy -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DMODBUS_TOOLS_BUILD_TESTS=OFF -DMODBUS_TOOLS_ENABLE_CLANG_TIDY=ON
cmake --build build_tidy --target core infra --parallel
```

---

## Build Options Reference

| CMake Option | Default | Description |
|:---|:---:|:---|
| `MODBUS_TOOLS_BUILD_TESTS` | `OFF` | Fetch GoogleTest and compile unit/integration test suites |
| `MODBUS_TOOLS_ENABLE_ASAN` | `OFF` | Enable AddressSanitizer (MSVC `/fsanitize=address`, Clang/GCC `-fsanitize=address`) |
| `MODBUS_TOOLS_ENABLE_UBSAN` | `OFF` | Enable UndefinedBehaviorSanitizer (Clang/GCC) |
| `MODBUS_TOOLS_ENABLE_CLANG_TIDY` | `OFF` | Run `clang-tidy` checks during compilation |
| `MODBUS_TOOLS_ENABLE_VERBOSE_RUNTIME_LOGS` | `OFF` | Flush `spdlog` on `info` level (`ON`) or `warn` level (`OFF`) |
| `MODBUS_TOOLS_ENABLE_PARALLEL_COMPILE` | `ON` | Enable parallel compilation (`/MP`) for MSVC |
| `MODBUS_TOOLS_ENABLE_PCH` | `ON` | Enable precompiled headers |
| `MODBUS_TOOLS_UPDATER_SHA256` | `""` | Expected 64-char hex SHA256 of `updater.exe` (required for Windows `Release` builds) |
| `ENABLE_COVERAGE` | `OFF` | Enable code-coverage instrumentation for test targets (`tests/CMakeLists.txt`) |

---

## CI Architecture & Quality Gates

GitHub Actions enforces quality gates on Windows and Linux, with an additional compile check on macOS:

- **Pull Requests & Pushes to `main`**: Builds and runs the lite test targets (`test_core_logic`, `test_qt_core`, `test_ui_widgets`).
- **Formatting**: Pull requests run `clang-format` 20.1.8 on changed lines only (`scripts/check-format-diff.sh`).
- **Static Analysis**: Linux CI runs blocking `clang-tidy` with `WarningsAsErrors: '*'` on the `core` and `infra` targets.
- **Fuzz Testing**: Deterministic parser fuzz suite (`test_modbus_fuzz`) runs under Linux ASan on manual `workflow_dispatch` runs with `run_tests=true` and `sanitizer=asan`.
- **Architectural Linting**: CI verifies that platform APIs and macros do not leak into `core/update/` and `infra/logging/`, runs a regression guard keeping `forceReset()` out of production code (already removed from `StateMachineBase.h`), and runs layered architecture guards (`scripts/ci_guards.sh`) on Linux.

---

## Repository Structure

```text
Modbus-Tools/
├── .github/        CI, Qt probe, and release workflows (ci.yml, probe.yml, release.yml)
├── app/            Desktop executable entry point (main.cpp, app.rc)
├── assets/         Application logo and Lucide SVG icons (with ISC LICENSE)
├── core/           Domain logic: modbus/, analyzer/, common/, polling/, update/
├── infra/          Infrastructure: io/, logging/, config/, platform/ (win/, posix/)
├── ui/             Presentation layer: application/ (presenters, coordinators), shell/, common/, views/, widgets/, i18n/
├── updater/        Windows standalone native Win32 updater (no Qt dependencies)
├── third_party/    Vendored dependencies (spdlog git submodule)
├── tests/          GoogleTest suites: unit/, integration/, mocks/, helpers/, ci/ guard baselines
├── cmake/          Translation embedding helper (GenerateEmbeddedI18nQrc.cmake)
├── scripts/        CI guards, format-diff checker, and packaging/ (deploy-linux.sh)
└── docs/           User guides, glossary, images, and Architecture Decision Records (ADR)
```

---

## Architectural Invariants & ADRs

Summary of invariants in [docs/adr/README.md](docs/adr/README.md):

- **No Exceptions**: First-party targets compile with `-fno-exceptions`; errors use `Result<T, E>` or `std::optional`.
- **UI Thread Safety**: Cross-thread `QWidget` access is disallowed; worker communication uses `moveToThread` and queued signal/slot connections.
- **Domain Independence**: `core/` has no `QtWidgets` dependency.
- **Portable Storage**: Writable paths resolve via `PathResolver` (exe-dir portable layout). Direct `applicationDirPath()` outside `infra/platform/` (aside from the existing fallback in `core/update/PlatformUpdateInstallStrategy.cpp`) and `QStandardPaths::writableLocation` are disallowed.

---

## Pre-Submission Checklist

- [ ] Unit and regression tests pass (`ctest --test-dir build --output-on-failure`; add `-C Release` for multi-config generators).
- [ ] Changed lines pass `clang-format` (`bash scripts/check-format-diff.sh origin/main`).
- [ ] Static analysis passes on `core` and `infra` with zero warnings (`MODBUS_TOOLS_ENABLE_CLANG_TIDY=ON`).
- [ ] Commit messages follow Conventional Commits with DCO sign-off (`git commit -s`).
- [ ] Invariants in [docs/adr/README.md](docs/adr/README.md) remain satisfied.
- [ ] UI text and documentation follow terminology in [docs/glossary.md](docs/glossary.md).
