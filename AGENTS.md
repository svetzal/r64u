# Agent Instructions

Why this project exists and what problem does it solve: @CHARTER.md

This project uses **Stride** for task management. Configuration is in `.stride.md` and `.stride_auth.md`.

## Branching Model

This project follows **trunk-based development**. `main` is the only long-lived branch. All work lands on `main` via direct commit. Feature branches are not pushed to `origin` and pull requests are not used. Short-lived local working branches (e.g., hopper worktrees) are merged to `main` and deleted locally before work is considered complete.

## C++/Qt Development

**Use the `cpp-qt-craftsperson` agent** for all C++/Qt coding and testing tasks. This agent ensures:
- Memory safety and proper RAII patterns
- Modern C++ compliance (C++17/20)
- Qt best practices (signals/slots, object ownership, threading)
- CMake configuration quality
- Comprehensive testing with Qt Test

Invoke proactively after implementing features, before committing code, or when reviewing C++/Qt changes.

## Bug Fixing Workflow

**Always create a failing test before fixing a bug.** This ensures:
- The bug is reproducible and understood
- The fix actually addresses the problem
- The bug cannot regress in the future

**Workflow:**
1. **Reproduce** - Understand and document the bug behavior
2. **Write a failing test** - Create a test that demonstrates the bug (test should FAIL)
3. **Verify the test fails** - Run the test to confirm it captures the bug
4. **Fix the bug** - Implement the minimal fix
5. **Verify the test passes** - Run the test to confirm the fix works
6. **Run all tests** - Ensure no regressions

**Example:**
```cpp
// Test written BEFORE the fix - this should fail initially
void TestTransferQueue::testConnectionLostMidTransfer()
{
    // Setup: start a download
    queue->enqueueDownload("/remote/file.txt", localPath);
    mockFtp->mockProcessNextOperation();  // Start transfer

    // Simulate connection loss mid-transfer
    mockFtp->mockSimulateDisconnect();

    // Bug: item stays InProgress forever instead of failing
    // This test will FAIL until we fix the bug
    QCOMPARE(queue->data(index, StatusRole).toInt(),
             static_cast<int>(TransferItem::Status::Failed));
}
```

**If a test cannot be written** (e.g., pure UI timing issue), document why in the commit message and create a Stride task to add testability for that scenario.

## Build Environment

Qt 6.11.2 is installed at `~/Qt/6.11.2/macos`, matching the version CI builds releases with (installed with aqtinstall: `aqt install-qt mac desktop 6.11.2 clang_64 -m qtmultimedia -O ~/Qt`). Keep the local Qt version in step with `QT_VERSION` in `.github/workflows/build.yml`; layout and behaviour can differ between Qt patch releases. Older versions under `~/Qt/` (6.10.1 and earlier) are only for comparison.

```bash
# Build and run all tests (preferred method)
./build_test.sh

# Quick incremental build (skips cmake configure)
./build_test.sh --quick

# Run the app
open build/r64u.app  # macOS
```

The `build_test.sh` script handles configure, build, and test execution with formatted output and summary.

## GitHub Builds

GitHub builds once a day, at 07:17 UTC (`.github/workflows/build.yml`), and never
on a push: a build of every platform takes over an hour. Test with local builds,
and do not wait for GitHub before moving on.

- The nightly builds the newest version tag if that has no release yet, and
  publishes it. Otherwise it builds the latest commit of `main`, or nothing if
  the last successful build was of that commit.
- It is the only check that the code compiles on Linux and Windows. It does not
  run the tests. At the start of a session, look at the last one
  (`gh run list --limit 3`) and fix it first if it failed.
- GitHub switches scheduled builds off after 60 days without a commit; turn them
  back on with `gh workflow enable build.yml`.

## Quality Gates

Always cap build parallelism (`-j 4`). The generator is Unix Makefiles, where a bare `--parallel` or `make -j` runs unlimited jobs and exhausts memory on a full rebuild.

Quality gates use CMake targets. All targets must be run from the project root directory.

```bash
# Run all tests
cmake --build build --target all -j 4 && cd build && ctest --output-on-failure

# Static analysis with cppcheck (Qt-aware suppressions configured in cmake/)
cmake --build build --target cppcheck

# Code formatting check (CI mode — fails if files need reformatting)
cmake --build build --target format-check

# Apply formatting (formats in-place)
cmake --build build --target format

# Run all quality checks at once (format-check + cppcheck)
cmake --build build --target quality

# Code coverage (Apple LLVM profdata/llvm-cov, not lcov)
cmake -B build -S . -DCMAKE_PREFIX_PATH=$HOME/Qt/6.11.2/macos -DCMAKE_BUILD_TYPE=Debug -DBUILD_COVERAGE=ON
cmake --build build -j 4
cmake --build build --target coverage -j 4

# AddressSanitizer + UBSan
cmake -B build_asan -S . -DCMAKE_PREFIX_PATH=$HOME/Qt/6.11.2/macos -DSANITIZER="address;undefined"
cmake --build build_asan -j 4
cd build_asan && ctest --output-on-failure

# ThreadSanitizer (optional)
cmake -B build_tsan -S . -DCMAKE_PREFIX_PATH=$HOME/Qt/6.11.2/macos -DSANITIZER=thread
cmake --build build_tsan -j 4
cd build_tsan && ctest --output-on-failure
```

> **Note on clang-tidy and clang-format**: Homebrew LLVM is installed keg-only.
> CMake automatically finds it via the HINTS in `cmake/StaticAnalysis.cmake` and
> `cmake/Formatting.cmake`. No PATH change is needed for CMake targets.
> To use the tools directly in the shell, add to your profile:
> ```bash
> export PATH="/opt/homebrew/opt/llvm/bin:$PATH"
> ```

## Stride Workflow

Task management runs through the `stride` Claude Code plugin
(`/plugin marketplace add cheezy/stride-marketplace` then
`/plugin install stride@stride-marketplace`). Its skills own the API contract:
use `stride-workflow` to claim, work and complete a task, and
`/stride:create-tasks` or `/stride:create-goals` to file new work. Do not
hand-write the claim or complete requests; the required fields change with the
plugin version, and the plugin executes the `.stride.md` hooks itself around
each API call. The onboarding document at
`https://www.stridelikeaboss.com/api/agent/onboarding` is the reference when the
plugin is unavailable. The token lives in the gitignored `.stride_auth.md`.

Because the hooks run unattended, every command in `.stride.md` must obey the
build rules above: a job cap of four and no pull requests.

## Landing the Plane (Session Completion)

**When ending a work session**, you MUST complete ALL steps below. Work is NOT complete until `git push` succeeds.

**MANDATORY WORKFLOW:**

1. **File tasks for remaining work** - Create Stride tasks for anything that needs follow-up
2. **Run quality gates** (if code changed) - Tests, linters, builds
3. **Update task status** - Complete finished work via Stride API
4. **PUSH TO REMOTE** - This is MANDATORY:
   ```bash
   git pull --rebase
   git push
   git status  # MUST show "up to date with origin"
   ```
5. **Clean up** - Clear stashes, prune remote branches
6. **Verify** - All changes committed AND pushed
7. **Hand off** - Provide context for next session

**CRITICAL RULES:**
- Work is NOT complete until `git push` succeeds
- NEVER stop before pushing - that leaves work stranded locally
- NEVER say "ready to push when you are" - YOU must push
- If push fails, resolve and retry until it succeeds

## Release Process

### Version Number Location

The **single source of truth** for the version number is in `CMakeLists.txt`:

```cmake
project(r64u
    VERSION X.Y.Z
    ...
)
```

This version automatically propagates to:
- `src/version.h` (generated at build time via `configure_file`)
- macOS `Info.plist` bundle version
- CPack package versions (DMG, DEB, RPM, NSIS)
- Application `--version` output

### Pre-Release Checklist

1. **Update version number** in `CMakeLists.txt`
   ```cmake
   project(r64u
       VERSION 0.5.1  # Update this line
       ...
   )
   ```

2. **Build and run tests**
   ```bash
   ./build_test.sh
   ```

3. **Update CHANGELOG.md**: give the version its own `## [X.Y.Z] - date` section and
   comparison link. The nightly puts that section on the GitHub release page.

### Creating a Release

1. **Commit all changes** including the version bump:
   ```bash
   git add -A
   git commit -m "Release vX.Y.Z"
   ```

2. **Push to remote**:
   ```bash
   git push
   ```

3. **Create and push the tag**:
   ```bash
   git tag vX.Y.Z
   git push origin vX.Y.Z
   ```

The tag does not start a build. The next nightly (see [GitHub Builds](#github-builds))
builds the tagged commit instead of the latest one, and:
- Builds for all platforms (macOS, Linux, Windows)
- Signs and notarizes the macOS DMG
- Creates DEB/RPM packages for Linux
- Creates NSIS installer and ZIP for Windows
- Publishes all artifacts as a GitHub Release

If that fails, every following nightly tries again until the newest tag has a
release. To release without waiting for the night: `gh workflow run build.yml`.

### Version Numbering Convention

We use semantic versioning (MAJOR.MINOR.PATCH):
- **MAJOR**: Breaking changes or significant new functionality
- **MINOR**: New features, backward compatible
- **PATCH**: Bug fixes, minor improvements

## Naming Conventions

Each suffix or prefix represents a distinct architectural role. New classes must fit one of these categories:

| Suffix/Prefix | Role | Examples |
|---------------|------|----------|
| `I*` prefix | Abstract interface/gateway for dependency injection; error-emitting interfaces inherit `IErrorEmitter` | `IFtpClient`, `IRestClient`, `ICredentialStore`, `IErrorEmitter` |
| `*Core` (namespace) | Pure functions and data types, no I/O or state | `ftpcore`, `transfercore` |
| namespace (no suffix) | Pure-function utility class wrapped in a descriptive namespace | `petscii::PetsciiConverter`, `diskimage::DiskImageReader`, `sidfile::SidFileParser`, `menubar::Builder` |
| `*Service` | Stateful capability provider with signals, timers, external I/O | `StatusMessageService`, `TransferService`, `StreamingService`, `ConfigFileLoaderService`, `RemoteFileOperationsService` |
| `*Manager` | Internal lifecycle/state manager for a subsystem (not user-facing) | `BatchManager`, `TransferTimeoutManager` |
| `*Controller` | Mediates between UI and business logic | `FileActionController`, `ConnectionUIController` |
| `*Coordinator` | Orchestrates multi-step operations across components | `RecursiveScanCoordinator`, `PanelCoordinator` |
| `*Handler` | Translates/processes events from one layer to another | `TransferFtpHandler`, `FtpResponseHandler`, `ErrorHandler`, `ConnectionTestHandler` |

**Key distinctions:**
- `*Service` vs `*Manager`: Services are user-facing capability providers; Managers are internal lifecycle helpers for a subsystem.
- `I*` vs abstract class: All abstract contracts used for dependency injection use the `I*` prefix.
- namespace (no class suffix) vs `*Core` namespace: Use a plain namespace for a single utility class (e.g. `petscii::PetsciiConverter`); use `*Core` for a namespace containing multiple free functions and types (e.g. `ftpcore`).
- `PlatformKeychain`: The platform-specific static keychain utility (distinct from `ICredentialStore` interface and `SystemCredentialStore` adapter).
- Do not use `*Strategy` suffix — use the `I*` prefix for all abstract contracts.

## Source Directory Layout

The project uses six directories for production code beneath `src/`:

| Directory | Contains |
|-----------|----------|
| `src/core/` | All `*Core` namespaces (pure functions and data types, no I/O or state) and pure-function/data-structure utility classes. Includes parsers (`HvscParser`, `SonglengthsParser`), type-safe helpers (`FtpClientMixin`, `NetworkErrorUtils`), and every `*core.h/.cpp` pair. New pure logic belongs here. |
| `src/ftp/` | FTP protocol value types with no service-layer dependencies: `FtpEntry`, `FtpCommandQueue`, `FtpTransferState`, and FTP coordinator classes (`RecursiveScanCoordinator`, `RemoteDirectoryCoordinator`, `FolderOperationCoordinator`). |
| `src/services/` | Stateful `*Service` classes, gateway interfaces (`I*`), service-wiring types, and non-UI `*Manager`/`*Handler`/wiring classes (e.g. `TransferManager`, `BatchManager`, `TransferFtpHandler`, `TransferWiring`). No `*core.h` files live here. |
| `src/models/` | Qt view-model classes (`QAbstractItemModel`/`QSortFilterProxyModel` subclasses) and model-role state holders: `RemoteFileModel`, `LocalFileProxyModel`, `TransferQueue`, `ConfigurationModel`. |
| `src/ui/` | UI-tied `*Controller`/`*Coordinator`/`*Handler`/builder classes (e.g. `ConnectionTestHandler`, `FileActionController`, `PanelCoordinator`) and all Qt widget/dialog subclasses. |
| `src/utils/` | Cross-cutting non-Qt utilities: `logging`, `RollingStats`. |

Include paths reflect these boundaries:
- Code in `src/core/` uses `"core/<name>.h"` when referencing other `src/core/` files from outside that directory.
- Code in `src/ftp/` uses `"ftp/<name>.h"` when referenced from outside `src/ftp/`.
- `src/services/` headers use `"services/<name>.h"` from other directories.
- `src/models/` headers use `"models/<name>.h"` from outside that directory.
- `src/ui/` headers use `"ui/<name>.h"` from outside that directory.
- `src/utils/` headers use `"utils/<name>.h"` from outside that directory.

**Role-to-location mapping:** non-UI `*Manager`/`*Handler`/wiring classes belong in `src/services/`; UI-tied equivalents in `src/ui/`; Qt view-models in `src/models/`; pure functions and data types in `src/core/`.

## Error Handling Strategy

All error conditions must reach the user through the signal chain:

1. **Service/model layer** emits `errorReported(ErrorCategory, ErrorSeverity, title, details)` via the `IErrorEmitter` base class
2. **`ErrorHandler::registerSource(IErrorEmitter*)`** wires that single signal to `handleError()` in one call
3. **ErrorHandler** categorizes, logs, and displays via status bar or dialog

**Rules for new code:**
- Every new error source class must inherit from `IErrorEmitter` (defined in `src/services/ierroremitter.h`) instead of `QObject` directly.
- Register it with `ErrorHandler::registerSource()` — no per-signal lambdas or bespoke connect calls.
- Emit `errorReported(category, severity, title, details)` from any code path that reports an error. `ErrorCategory` and `ErrorSeverity` are defined in `src/services/errortypes.h`.
- Do NOT add new bespoke signal names (`*Failed`, `*Error`, etc.) or new `handle*` slots on `ErrorHandler`.
- Never silently return from a function that the user initiated. Emit `errorReported` or log a warning.
- Guard clauses for null dependencies: `qCWarning` + early return is acceptable for internal precondition failures.
- Guard clauses for user-facing operations (transfers, connections): must emit `errorReported`.
- Optional/headless callbacks (e.g., model callbacks in tests) may use `qCDebug` level only.

**Known exception:** `RemoteFileModel` inherits `QAbstractItemModel` (not `IErrorEmitter`) and is wired via a legacy `errorOccurred` connection in `connectSources()`. Do not add new exceptions.

**Domain signals vs error signals:** Some intermediate classes use `*Failed` signals purely as state-transition or funneling signals within a subsystem — not as independent error paths. These are permitted **only** when the entire chain terminates at exactly one `errorReported()` boundary that is registered with `ErrorHandler`. Examples: `FolderOperationCoordinator::operationFailed`, `TransferFtpHandler::operationFailed`, `TransferDispatchHandler::operationFailed`, `TransferDeleteHandler::operationFailed`, `SingleFileEnqueueHandler::operationFailed`, `TransferManager::operationFailed`, `TransferQueue::operationFailed`, and `RecursiveScanCoordinator::downloadDirectoryFailed` (via `TransferManager::operationFailed`) all funnel through `TransferService::operationFailed → errorReported`; `RemoteListingCoordinator::listingFailed` funnels through `RemoteFileModel::errorOccurred` (the known exception above). Likewise `IRestClient::streamStartFailed → IStreamControlService::startFailed` funnels through `StreamingService → errorReported`, so stream requests use their own REST signals and never `operationFailed`, which would report each of them again; `IRestClient::streamStopFailed` is only logged, because the user has already stopped watching. In the same way `IRestClient::inputEventsFailed` funnels through `KeyboardInputService → errorReported`, once until key events succeed again, and `inputEventsUnsupported` is no error: the service falls back to the keyboard buffer. Only while the keys work a joystick, for which there is no fallback, does the service report it, and `KeyboardInputService::joystickUnavailable` then switches the button off. Do NOT register any of these intermediate emitters directly with `ErrorHandler` — that would double-report the same error to the user.

**Connection failures — who reports what:** `IRestClient::connectionError` is not forwarded to `errorReported`; `DeviceConnectionManager` reports it, once per attempt. `DeviceConnectionManager` itself is not registered with `ErrorHandler` either: `DeviceRelocationCoordinator` is registered in its place and relays its errors, because it holds the failure of an attempt back while it looks for the device at another address, and drops it when the user accepts the new address.

**Shared FTP client — who reports what:** the FTP client is shared (remote browser, previews, playlist song lengths, config loader, remote file operations, transfer queue), so it reports to the user **only failures of the connection itself** — socket errors, rejected login, connection timeout, a dropped connection — via `IFtpClient::error() → errorReported`. **A failure that ends a specific request is reported only by the component that made the request.** The client emits `IFtpClient::operationFailed(operation, remotePath, localPath, message)` for it (and not `error()`); the requester matches its own requests by operation and path, ignores everyone else's, and reports its failure through its own registered `errorReported` path. Any new code that calls `list()`, `download()`, `downloadToMemory()`, `upload()`, `makeDirectory()`, `removeDirectory()`, `remove()`, `rename()` or `changeDirectory()` on the shared client must therefore handle `operationFailed` for those requests — otherwise their failures reach nobody. `tests/test_ftperrorreporting.cpp` checks end to end that each failure reaches the user exactly once.
