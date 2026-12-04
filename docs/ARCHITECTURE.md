# FindWord Architecture

## Overview

FindWord is a lightweight, offline English-Chinese dictionary for Windows, built as a single-file native executable with zero runtime dependencies. The architecture prioritizes performance, reliability, and minimal resource consumption while providing intelligent text capture across diverse applications.

## Core Design Principles

### 1. Single-File Static Binary
- **Language**: C++17 with Win32 API
- **Compiler**: MSVC with `/MT` (static CRT linking)
- **Size**: ~1.45 MB executable
- **Dependencies**: None (SQLite amalgamation embedded, GDI+/DWM linked statically)
- **Target**: Windows 10/11 x64

### 2. Zero Network Communication
- 100% local SQLite database queries
- No telemetry, analytics, or external API calls
- Dictionary import from user-provided UTF-8 CSV files
- Private data never leaves the machine

### 3. Minimal Resource Footprint
- **Idle CPU**: 0% (event-driven, no polling loops)
- **Private Memory**: ~1.69 MB at steady state
- **Query Latency**: 0.91 ms median (398,703 entries), 1.23 ms P95
- **Startup Time**: Instant (tray-only, deferred initialization)

## System Architecture

### Component Hierarchy

```
┌─────────────────────────────────────────────────────────────┐
│                       Main Process                          │
│  ┌────────────────┐  ┌──────────────┐  ┌────────────────┐ │
│  │  Tray Manager  │  │  Hotkey Loop │  │ Settings View  │ │
│  └────────┬───────┘  └──────┬───────┘  └────────┬───────┘ │
│           │                 │                    │          │
│           └─────────────────┴────────────────────┘          │
│                              │                              │
│                    ┌─────────▼─────────┐                   │
│                    │   Query Dispatch  │                   │
│                    └─────────┬─────────┘                   │
│           ┌──────────────────┼──────────────────┐          │
│           │                  │                  │          │
│  ┌────────▼───────┐  ┌──────▼─────────┐  ┌────▼──────┐  │
│  │ Capture Layer  │  │ Dictionary Core│  │Popup View │  │
│  │  (UIA + Copy)  │  │  (SQLite FTS)  │  │(Editorial)│  │
│  └────────┬───────┘  └────────────────┘  └───────────┘  │
│           │                                                │
└───────────┼────────────────────────────────────────────────┘
            │
    ┌───────▼──────────┐
    │  UIA Child Proc  │  (--uia flag, 500ms timeout)
    │  (Sandboxed)     │
    └──────────────────┘
```

### Core Components

#### 1. Capture Layer (`src/capture.cpp/h`)

**Dual-Strategy Text Acquisition:**

**Strategy A: UI Automation (Priority)**
- Launches isolated child process via `CreateProcessW` with `--uia` flag
- Child process lifetime: max 500ms (hard timeout)
- Uses `CUIAutomation8` (Windows 11) with fallback to `CUIAutomation`
- Traverses up to 32 parent nodes to reach `Document` root
- Supports cross-process embedded windows (WPS PDF, WebView2, ApplicationFrameHost)
- Filters out whitespace-only selections (zero-width chars, soft hyphens, `U+200B-U+200D`, `U+FEFF`)
- Main process protected from UIA provider hangs/crashes

**Strategy B: Simulated Copy (Fallback)**
- Hardware scancode injection via `SendInput` with `MapVirtualKeyW`
- Two-phase dispatch: `[Ctrl Down, C Down]` → `Sleep(12ms)` → `[C Up, Ctrl Up]`
- Waits for modifier key release (600ms max) before injection
- Clipboard lock retry: 40 attempts × 5ms = 200ms max
- Sequence number change monitoring: 100 attempts × 5ms = 500ms max
- **Terminal Safety**: Detects terminal windows (mintty, xshell, securecrt, windterm, wezterm, alacritty, tabby, Windows Terminal, PuTTY) and refuses to inject Ctrl+C
- **UIPI Detection**: Identifies elevated target windows via Token Integrity Level comparison, prompts user for manual copy

**Clipboard Preservation:**
- Supports text, RTF, HTML, `CF_BITMAP`, `CF_DIB`, `CF_DIBV5`, `CF_ENHMETAFILE`, `CF_METAFILEPICT`, `CF_PALETTE`
- GDI handle cloning with `CopyEnhMetaFileW`, `CopyMetaFileW`, `CreatePalette`
- Size limit: 128 MB total across all formats
- Concurrent modification detection via sequence number and owner HWND validation
- `nullptr` owner support (Qt, JetBrains IDEs calling `OpenClipboard(NULL)`)
- RAII cleanup prevents GDI object leaks

#### 2. Dictionary Core (`src/core.cpp/h`)

**SQLite WITHOUT ROWID Index:**
```sql
CREATE TABLE entries (
    word TEXT PRIMARY KEY,
    translation TEXT NOT NULL,
    phonetic TEXT,
    pos TEXT
) WITHOUT ROWID;
```

**Smart Normalization Pipeline:**
1. **Preprocessing**: Remove invisible chars (`U+00AD`, `U+200B-U+200D`, `U+2060`, `U+FEFF`)
2. **Ligature Expansion**: `ﬁ→fi`, `ﬂ→fl`, `ﬀ→ff`, `ﬃ→ffi`, `ﬄ→ffl`
3. **Hyphenation Folding**: `"approx-\r\n  imately"` → `"approximately"`
4. **Typographic Unification**: `'/'/'`→`'`, `‐/‑`→`-`
5. **Boundary Extension**: Full-width punctuation (`：；［］`), non-breaking spaces

**Lemmatization (Stemming) Pipeline:**
- Zero-cost fast path: Exact word match returns immediately
- Deduped candidate generation on cache miss:
  1. **Possessive**: `user's` → `user`
  2. **Hyphen Merge**: `inter-national` → `international`
  3. **Plurals**: `-ies→-y`, `-ves→-f/-fe`, `-ches/-shes/-xes/-zes/-ses/-oes→-remove-es`, `-s→-remove-s`
  4. **Past/Participle**: `-ied→-y`, `-ed→-remove-ed/-remove-d/double-consonant-restore`
  5. **Gerund**: `-ying→-ie`, `-ing→-remove-ing/+e/double-restore`
  6. **Comparative/Superlative**: `-ier/-iest→-y`, `-er/-est→-remove`
- Single persistent connection + reused prepared statement
- Displays lemma badge if matched form differs from query

#### 3. Editorial Oxford UI (`src/editorial.h`, `src/popup.cpp`, `src/settings_view.cpp`)

**Visual Design System:**

**Color Palette:**
- Warm Parchment canvas: `#F6F3EC` (settings), `#FCFBF8` (popup/cards)
- Oxford Forest Green: `#1F6E58` (primary), `#175645` (hover), `#114235` (pressed)
- Typography: `#24201D` (title), `#3A3530` (body), `#78716C` (auxiliary)

**Typography:**
- English titles: Georgia Bold (authentic dictionary feel)
- Chinese UI: Microsoft YaHei UI
- Phonetics: Segoe UI (full IPA support)
- Keycaps: Consolas Bold (monospace)

**DWM Modern Window Frame:**
- Windows 11: Native rounded corners via `DwmSetWindowAttribute(DWMWCP_ROUND)`
- Hardware-accelerated shadow (replaces crude `CS_DROPSHADOW`)
- Titlebar color blending with canvas (`DWMWA_CAPTION_COLOR`)
- Automatic degradation on Windows 10 (silent API failure)

**GDI+ Anti-Aliased Rendering:**
- Double-buffered: `CreateCompatibleDC` → GDI+ draw → `BitBlt`
- `SmoothingModeAntiAlias` for rounded rects, gradients, shadows
- ClearType GDI text rendering (better performance than GDI+ text)
- DPI-aware scaling: `px(int)` and `pxf(float)` helpers using `GetDpiForWindow`

**Custom Controls via Subclassing:**
- **Hotkey Input**: `SetWindowSubclass` on `HOTKEY_CLASS`, renders keycap badges, preserves `HKM_GETHOTKEY`
- **Capsule Toggles**: `SetWindowSubclass` on `BS_AUTOCHECKBOX`, renders toggle switch, preserves `BM_GETCHECK`
- **Status Badges**: Renders entry count with green dot or gray placeholder
- 100% state contract compatibility with automated tests

#### 4. Settings & Persistence (`src/settings_view.cpp`, `src/startup.cpp`)

**Configuration Storage:**
- Location: `%LOCALAPPDATA%\FindWord\settings.ini` (UTF-16 LE)
- Format: Custom INI parser (no external dependencies)
- Keys: `hotkey`, `copyFallback`, `autoStartup`
- Atomic writes with failure detection

**Auto-Startup Registration:**
- Registry path: `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
- Value: Absolute path to executable with `--data-dir` argument
- Path updates on save (supports portable relocations)
- Clear failure reporting on write errors

**Dictionary Import:**
- Background thread with progress callbacks (by CSV bytes read)
- Temporary database build: `dictionary.db.tmp`
- Atomic rename on success: `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING`
- Failure preserves existing database
- Validation: SQLite integrity check, sanity queries (`hello`, `function`, `pointer`, `thread`)

## Performance Characteristics

### Query Performance (398,703 entries)
- **Median**: 0.91 ms
- **P95**: 1.23 ms
- **Cold Start**: 1.06 ms (first query after import)
- **Max Observed**: 1.44 ms

### Memory Footprint
- **Idle Working Set**: 9.51 MB
- **Idle Private Memory**: 1.69 MB
- **Peak Import Memory**: 8.71 MB (import process only)

### Import Performance
- **398,703 entries** (23.18 MB CSV): 1,235.86 ms
- **Index Size**: 26.39 MB (SQLite WITHOUT ROWID)

### End-to-End Latency
- **Hotkey → Popup**: 106-138 ms (includes UIA + rendering)
- **Varies by app**: Native controls faster than web/Electron

## Compilation & Build

### Compiler Flags
```batch
/nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W4 
/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX
```

### Linked Libraries
- `user32.lib`, `gdi32.lib`, `shell32.lib` (Win32 core)
- `ole32.lib`, `oleaut32.lib`, `comctl32.lib` (COM/UI)
- `comdlg32.lib` (file dialogs)
- `uiautomationcore.lib` (UIA)
- `psapi.lib`, `advapi32.lib` (process/registry)
- `gdiplus.lib`, `dwmapi.lib` (via `#pragma comment(lib, ...)`)

### Build Output
- **Release EXE**: `dist/FindWord.exe` (~1.45 MB)
- **Build Command**: `build.cmd` (single-step MSVC compilation)

## Security & Safety

### Sandboxing
- UIA operations isolated in short-lived child processes
- Timeout enforcement prevents indefinite hangs
- Main process immune to provider crashes

### UIPI (User Interface Privilege Isolation)
- Detects elevated target windows via Token Integrity Level
- Refuses blind keystrokes to admin windows
- Suggests manual copy or running elevated

### Terminal Safety
- Hardcoded executable/class detection: `mintty.exe`, `xshell.exe`, `VirtualConsoleClass`, etc.
- Absolutely no Ctrl+C injection to terminals
- Passive clipboard read (user-initiated copy only)

### Clipboard Integrity
- Sequence number validation prevents race conditions
- Owner HWND tracking rejects concurrent modifications
- Unsupported formats safely skipped (no data loss)

## Testing Architecture

### Test Suites (see docs/TESTING.md)
1. `core_tests.exe`: Dictionary normalization, lemmatization, import (27 checks)
2. `capture_policy_tests.exe`: Selection validation rules (12 checks)
3. `capture_tests.exe`: Clipboard preservation, GDI handle lifecycle (29 checks)
4. `copy_owner_tests.exe`: Cross-process owner validation (13 checks)
5. `terminal_capture_tests.exe`: Terminal safety, elevated window detection (35 checks)
6. `startup_tests.exe`: Registry auto-startup (9 checks)
7. `integration.exe`: Full end-to-end desktop automation (55 checks)

### Testing Isolation
- `FINDWORD_TESTING` macro redirects registry to `HKCU\Software\FindWord.Tests`
- `--data-dir` flag isolates settings/database
- Independent test executables share source code with production

## Compatibility Matrix

### Supported Text Sources
- ✅ Native Win32 controls (EDIT, RICHEDIT)
- ✅ Modern browsers (Chrome, Edge via UIA)
- ✅ Office/WPS applications (Word, Excel, PowerPoint, PDF)
- ✅ Code editors (VS Code, Notepad++, Sublime Text)
- ✅ Electron apps (via UIA)
- ✅ Windows 11 UWP (cross-process ApplicationFrameHost)

### Known Limitations
- ❌ DRM-protected PDFs (UIA blocked by reader)
- ❌ OCR from images (not in scope)
- ⚠️ Terminal emulators (manual copy required)
- ⚠️ Admin-elevated windows (manual copy or run elevated)

### Platform Support
- **Windows 11**: Full feature set (rounded corners, DWM shadows)
- **Windows 10**: Functional (graceful degradation to rectangular windows)
- **Windows 7/8**: Not tested, likely compatible with API fallbacks

## Future Architecture Considerations

### Potential Enhancements
- [ ] Custom theme system (`editorial-theme.json`)
- [ ] Query history with LRU cache
- [ ] Example sentences from corpus
- [ ] Smooth card flip animations (GDI+ Matrix transforms)
- [ ] Plugin architecture for custom capture sources

### Non-Goals (By Design)
- ❌ Cloud sync / online dictionaries
- ❌ Audio pronunciation (keeps binary small)
- ❌ Sentence translation / AI integration
- ❌ Cross-platform (Win32-specific optimizations)

---

**Architecture Version**: 0.4.0  
**Last Updated**: 2026-12-05
