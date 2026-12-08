# FindWord Testing Guide

## Overview

FindWord maintains 100% test coverage of core functionality through 7 independent automated test suites, plus comprehensive integration and benchmark tests. All tests use the production codebase with the `FINDWORD_TESTING` macro for environment isolation.

**Total Test Coverage**: 155+ automated checks across all suites

## Test Suites

### 1. Core Tests (`core_tests.exe`)
**Coverage**: Dictionary normalization, lemmatization, CSV import, SQLite integrity  
**Checks**: 27

**Key Scenarios**:
- UTF-8 CSV parsing (with/without BOM)
- Word normalization: case-insensitive, whitespace trimming, punctuation boundaries
- PDF ligature expansion: `ﬁ→fi`, `ﬂ→fl`, `ﬀ→ff`, `ﬃ→ffi`, `ﬄ→ffl`
- Invisible character filtering: `U+00AD`, `U+200B-U+200D`, `U+2060`, `U+FEFF`
- Hyphenation folding: `"approx-\r\n  imately"` → `"approximately"`
- Full-width punctuation boundary detection: `［word］`
- Typographic quote unification: `'/'/'` → `'`
- Lemmatization: plural, past tense, gerund, possessive, comparative
  - `"retries"` → `"retry"`
  - `"translations"` → `"translation"`
  - `"inter-national"` → `"international"`
  - `"queried"` → `"query"`
  - `"configuring"` → `"configure"`
- Rejection of invalid inputs: multi-word, HTML tags, invalid UTF-8
- SQLite import with progress tracking (0-100%)
- Failed import preserves existing database
- Integrity validation after import

**Build & Run**:
```cmd
cd tests
build_core.cmd
cd ..
build\core_tests.exe
```

### 2. Capture Policy Tests (`capture_policy_tests.exe`)
**Coverage**: Selection validation rules, rejection criteria  
**Checks**: 12

**Key Scenarios**:
- Empty selection rejection
- Multi-word rejection
- Password field rejection (UIA `IsPassword` property)
- Multiple selection ranges rejection
- Oversized text rejection (>256 chars)
- Protected UIA elements rejection
- Valid single-word acceptance
- Whitespace and punctuation handling

**Build & Run**:
```cmd
cd tests
build_policy.cmd
cd ..
build\capture_policy_tests.exe
```

### 3. Clipboard Preservation Tests (`capture_tests.exe`)
**Coverage**: Multi-format backup/restore, GDI handle lifecycle  
**Checks**: 29

**Key Scenarios**:
- Text format backup and restoration
- RTF format preservation
- Bitmap (`CF_BITMAP`) cloning with pixel-perfect verification
- DIB/DIBV5 format support
- Enhanced metafile (`CF_ENHMETAFILE`) backup
- Metafile picture (`CF_METAFILEPICT`) backup
- Color palette (`CF_PALETTE`) backup
- Unsupported display formats (`CF_DSPENHMETAFILE`) rejection
- 128 MB total size limit enforcement
- 20 consecutive snapshots with zero GDI object leaks
- Concurrent clipboard modification detection
- Original content preservation on backup failure

**Build & Run**:
```cmd
cd tests
build_capture.cmd
cd ..
build\capture_tests.exe
```

### 4. Copy Owner Validation Tests (`copy_owner_tests.exe`)
**Coverage**: Cross-process clipboard owner validation  
**Checks**: 13

**Key Scenarios**:
- Same-process clipboard write acceptance
- Embedded child window process acceptance (WPS PDF scenario)
- Same-executable but non-embedded process rejection
- Foreign process rejection
- `nullptr` owner acceptance (Qt/JetBrains IDEs)
- Foreground window unchanged validation
- Concurrent clipboard modification rejection
- Process ID enumeration for target and child windows

**Build & Run**:
```cmd
cd tests
build_copy_owner.cmd
cd ..
build\copy_owner_tests.exe
```

### 5. Terminal Capture Tests (`terminal_capture_tests.exe`)
**Coverage**: Terminal safety, elevated window detection, passive capture  
**Checks**: 35

**Key Scenarios**:
- MobaXterm/PuTTY/mintty executable detection
- Terminal window class detection (`VirtualConsoleClass`)
- Absolutely no Ctrl+C injection to terminals
- Passive clipboard read (user-initiated copy only)
- UIA unavailable/empty handling
- UIA helper process launch failure safety
- UIA timeout (500ms) enforcement
- Elevated window detection via Token Integrity Level comparison
- Admin window rejection with clear error message
- Protected/multiple selection rejection in terminals
- Concurrent clipboard update detection
- Foreign clipboard owner rejection
- Oversized text rejection
- Foreground window change detection
- Unchanged clipboard for passive reads (no injection)

**Build & Run**:
```cmd
cd tests
build_terminal.cmd
cd ..
build\terminal_capture_tests.exe
```

### 6. Startup Registry Tests (`startup_tests.exe`)
**Coverage**: Auto-startup registry operations  
**Checks**: 9

**Key Scenarios**:
- Registry path: `HKCU\Software\FindWord.Tests\Application\Run` (isolated)
- Enable auto-startup with absolute executable path
- Disable auto-startup (registry value deletion)
- Read-only registry failure reporting
- Path update on executable relocation
- Multiple enable/disable cycles
- Persistence across application restarts

**Build & Run**:
```cmd
cd tests
build_startup.cmd
cd ..
build\startup_tests.exe
```

### 7. Integration Tests (`integration.exe`)
**Coverage**: Full end-to-end desktop automation  
**Checks**: 78 on a desktop with a supported clipboard

**Key Scenarios**:
- Application lifecycle: launch, tray icon detection, graceful exit
- Global hotkey registration and conflict detection
- Side-button lookup with XButton1 or XButton2, alongside the keyboard shortcut
- Press and release delivery to the foreground app for unbound buttons, including after disabling the binding
- Saved mouse binding on restart and the disabled default for older settings files
- Settings window: open, modify hotkey, enable/disable options, save
- Dictionary import: file dialog, progress tracking, success/failure handling
- Text capture: Win32 EDIT control selection via UIA
- Popup display: non-intrusive (no focus steal), correct positioning
- Popup content: Chinese translation, phonetic, part-of-speech
- Popup dismissal: Esc key, external click
- Clipboard protection: file dialog blocks query, concurrent operation safety
- Settings persistence: restart application, verify saved hotkey
- Hotkey conflict: attempt to register occupied key, verify error message
- Copy fallback toggle: enable/disable in settings
- Multiple consecutive queries without interference
- Database removal: test fallback behavior
- Settings read-only failure detection

**Build & Run**:
```cmd
cd tests
build_integration.cmd
cd ..
build\integration.exe
```

**Note**: Integration tests create temporary Win32 windows and simulate user interactions. Run in a stable desktop environment (not via RDP/SSH).

## Performance Benchmarks

### Dictionary Query Benchmark (`benchmark.exe`)

**Test Configuration**:
- Dictionary: 398,703 entries (ECDICT large dataset)
- Queries: 3,000 randomized lookups
- Target words: `hello`, `function`, `manual`, `pointer`, `thread`, `process`, `compile`, `debug`, `argument`, `directory`

**Build & Run**:
```cmd
cd tests
build_benchmark.cmd
cd ..
build\benchmark.exe
```

**Expected Results** (reference machine: Windows 11, 32 logical cores):
- **Median Latency**: 0.91 ms
- **P95 Latency**: 1.23 ms
- **P99 Latency**: <1.5 ms
- **Cold Start** (first query): 1.06 ms
- **Max Observed**: 1.44 ms

**Idle Resource Usage**:
- **CPU**: 0% (event-driven, no polling)
- **Working Set**: 9.51 MB
- **Private Memory**: 1.69 MB

**Import Performance**:
- **CSV Size**: 23.18 MB (398,703 entries)
- **Import Time**: 1,235.86 ms
- **Index Size**: 26.39 MB (SQLite WITHOUT ROWID)
- **Peak Memory**: 8.71 MB (import worker thread)

### End-to-End Latency

**Hotkey → Popup Display**: 106-138 ms (includes UIA + rendering)

**Breakdown**:
- UIA child process spawn: ~20-30 ms
- Text selection read: ~10-20 ms (native controls) to ~50-80 ms (web/Electron)
- Dictionary query: ~1 ms
- Popup rendering: ~5-10 ms
- Total variability due to target application's UIA provider responsiveness

## Building All Tests

### Prerequisites
- **Compiler**: MSVC (Visual Studio 2019+ or Build Tools)
- **Platform**: Windows 10/11 x64
- **Environment**: Developer Command Prompt for VS

### One-Command Build

Build the main application and all tests:
```cmd
build.cmd
cd tests
for %f in (build_*.cmd) do call %f
cd ..
```

### Individual Suite Builds

Each test suite has a dedicated build script in `tests/`:
- `build_core.cmd` → `build/core_tests.exe`
- `build_capture.cmd` → `build/capture_tests.exe`
- `build_policy.cmd` → `build/capture_policy_tests.exe`
- `build_copy_owner.cmd` → `build/copy_owner_tests.exe`
- `build_terminal.cmd` → `build/terminal_capture_tests.exe`
- `build_startup.cmd` → `build/startup_tests.exe`
- `build_integration.cmd` → `build/integration.exe`
- `build_benchmark.cmd` → `build/benchmark.exe`

### Compiler Flags (Common)

```batch
/nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W4
/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX
/DFINDWORD_TESTING
/Isrc /Ivendor
```

**Key Flags**:
- `/MT`: Static CRT linking (no DLL dependencies)
- `/DFINDWORD_TESTING`: Isolates registry/settings paths
- `/W4`: Warning level 4 (zero warnings enforced)

## Running Full Test Matrix

### Automated Test Run

```cmd
@echo off
setlocal enabledelayedexpansion

set PASSED=0
set FAILED=0

for %%t in (
    core_tests.exe
    capture_policy_tests.exe
    capture_tests.exe
    copy_owner_tests.exe
    terminal_capture_tests.exe
    startup_tests.exe
    integration.exe
) do (
    echo.
    echo ======================================
    echo Running %%t
    echo ======================================
    build\%%t
    if errorlevel 1 (
        echo [FAILED] %%t
        set /a FAILED+=1
    ) else (
        echo [PASSED] %%t
        set /a PASSED+=1
    )
)

echo.
echo ======================================
echo Test Summary
echo ======================================
echo Passed: !PASSED!
echo Failed: !FAILED!

if !FAILED! gtr 0 exit /b 1
```

Save as `run_tests.cmd` and execute from project root.

## Test Data Isolation

### Registry Isolation
- Production: `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
- Testing: `HKCU\Software\FindWord.Tests\Application\Run`

### File System Isolation
- Production: `%LOCALAPPDATA%\FindWord\`
- Testing: `--data-dir build\test-data` (or `build\integration-data`)

### Benefits
- Tests never modify user's dictionary or settings
- Safe to run on development machines with FindWord installed
- Parallel execution possible (with different data dirs)

## Continuous Integration Considerations

### CI-Friendly Execution
Tests are designed for headless execution but integration tests require:
- Active desktop session (not RDP/SSH without session 0 access)
- Window creation/interaction permissions
- Clipboard access

### Recommended CI Strategy
1. **Unit Tests** (core, capture, policy, copy_owner, terminal, startup): Run on all commits
2. **Integration Tests**: Run on release branches or manually triggered
3. **Benchmarks**: Run periodically for performance regression detection

## Debugging Test Failures

### Verbose Output
Tests print assertion details on failure:
```
Assertion failed: expected "hello" to be found in dictionary
  Query: "hello"
  Returned: (null)
  Database: build/test-data/dictionary.db
  Entries: 0
```

### Common Failure Modes
1. **Dictionary not imported**: Ensure `examples/sample_dictionary.csv` exists
2. **Clipboard busy**: Close applications with active clipboard monitoring
3. **Hotkey conflict**: Close applications using F2 (or test-registered keys)
4. **Window focus issues**: Run in foreground desktop session
5. **Timing sensitivity**: Integration tests may need adjustment for slower machines

### Test Artifacts
- `build/test-data/` - Test databases and settings
- `build/*.log` - Verbose test output (if logging enabled)
- `build/*.json` - Benchmark results

## Test Coverage Gaps (Known Limitations)

### Not Covered by Automated Tests
- ❌ Real third-party application compatibility (Chrome, VS Code, WPS)
- ❌ Multi-monitor DPI scaling edge cases
- ❌ Actual Windows startup (registry tested, not reboot)
- ❌ Terminal emulator live interaction (safety tested, not SSH sessions)
- ❌ Admin-elevated window interaction (detection tested, not actual elevation)
- ❌ Long-term stability (memory leaks tested in loops, not multi-day runs)

### Manual Verification Required
- Cross-application clipboard preservation (Office → FindWord → paste)
- Real PDF ligature/hyphenation handling
- Unicode edge cases beyond test samples
- Accessibility tool compatibility (screen readers)
- Windows 10 graceful degradation (rounded corners → rectangles)

## Regression Testing Protocol

### Before Each Release
1. Build all tests with zero warnings
2. Run full test matrix (155 checks)
3. Execute benchmark and verify <5% performance variance
4. Manual smoke test:
   - Import `examples/sample_dictionary.csv`
   - Query 10 words in Notepad
   - Verify popup styling and content
   - Test hotkey conflict detection
   - Enable/disable auto-startup
5. Verify on clean VM (optional)

### After Each Bug Fix
1. Add reproducing test case first (should fail)
2. Implement fix
3. Verify new test passes
4. Run full regression suite
5. Update CHANGELOG.md

---

**Testing Documentation Version**: 0.4.0  
**Last Updated**: 2026-12-05  
**Total Automated Checks**: 155+
