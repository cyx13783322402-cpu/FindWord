# Changelog

All notable changes to FindWord are documented in this file.

## [0.4.1] - 2026-12-08

- Added an optional mouse shortcut for selection lookup. Assign the Back or Forward side button in settings. The keyboard shortcut remains available.
- Added a Windows portable package with the same 398,703-entry dictionary as v0.4.0, plus Chinese setup and upgrade instructions.

## [0.4.0] - 2026-12-05

### Editorial Oxford UI - Complete Visual Overhaul

**Visual Design System**
- Implemented Editorial Oxford book-style theme with warm parchment colors (`#F6F3EC` canvas, `#FCFBF8` cards)
- Oxford Forest Green accent palette (`#1F6E58` primary, hover/pressed gradients)
- Typography hierarchy: Georgia Bold for English headings, Microsoft YaHei UI for Chinese, Segoe UI for phonetics
- Three-color capsule badge system: phonetic (sand), lemma (light green), part-of-speech (warm white)

**Modern Window Framework**
- Windows 11 DWM native rounded corners via `DwmSetWindowAttribute`
- Hardware-accelerated shadows (replaces `CS_DROPSHADOW`)
- Titlebar color blending with canvas background
- Automatic graceful degradation on Windows 10

**Popup Window Redesign**
- Ivory card background with warm stone 1px border
- Left Oxford green bookmark indicator (4×24px rounded capsule)
- Adaptive title font: Georgia Bold 24px for English, YaHei Semibold 20px for Chinese
- Structured content display: phonetic badge, lemma badge ("原型 xxx"), POS capsule
- Intelligent definition paragraphing with 6px breathing space
- Auto-detect part-of-speech prefixes (`n.`, `v.`, `adj.`) and bold in Oxford green
- Ultra-thin scrollbar (4px) for long definitions
- Bottom interactive hint bar: scroll reminder + 3D keycap `[Esc]` indicator

**Settings Window Modernization**
- Brand identity: 36×36px Oxford green gradient logo with centered "F"
- Tagline: "FindWord · 离线英汉词典 · 静享牛津书卷阅读体验"
- Dual-card layout (14px rounded corners, subtle shadows)
- Custom-drawn controls via `SetWindowSubclass`:
  - **Primary/Secondary Buttons**: Oxford green vs. ivory with hover/pressed states
  - **Hotkey Input**: 3D keycap badges with focused green outline + glow
  - **Capsule Toggles**: 40×22px smooth switch (green track when on, gray when off)
  - **Status Badge**: Green dot + "398,703 词条 · 已就绪" or gray placeholder
- 100% preserves native control state (`HKM_GETHOTKEY`, `BM_GETCHECK`)

**Rendering Technology**
- GDI+ anti-aliased drawing: rounded rectangles, gradients, shadows
- Double-buffered composition: `CreateCompatibleDC` → GDI+ draw → `BitBlt`
- ClearType GDI text rendering for performance
- DPI-aware scaling with `px(int)` and `pxf(float)` helpers
- RAII-managed GdiplusSession lifecycle

**Technical Preservation**
- Zero changes to core logic (`capture.cpp`, `core.cpp`, `startup.cpp`)
- All automated test contracts maintained (155 checks pass)
- Single-file EXE architecture preserved (~1.45 MB)

## [0.3.5] - 2026-12-04

### Major Bug Fixes & Compatibility Improvements

**Office/WPS Clipboard Format Support**
- Added `CF_ENHMETAFILE`, `CF_METAFILEPICT`, `CF_PALETTE` preservation
- Office/WPS graphics and charts no longer cause "unsupported clipboard format" error
- GDI handle cloning: `CopyEnhMetaFileW`, `CopyMetaFileW`, `CreatePalette`
- Proper ownership transfer to prevent leaks

**SendInput Robustness**
- Hardware scancode injection via `MapVirtualKeyW(MAPVK_VK_TO_VSC)`
- Two-phase dispatch: `[Ctrl Down, C Down]` → `Sleep(12ms)` → `[C Up, Ctrl Up]`
- Modifier release wait: 150ms → 600ms (30 → 120 retries)
- Clipboard lock retry: 60ms → 200ms (12 → 40 retries)
- Sequence change wait: 350ms → 500ms (70 → 100 retries)
- Fixes intermittent failures in Chromium/Electron apps

**Qt/JetBrains IDE Compatibility**
- Support for `OpenClipboard(NULL)` with `nullptr` owner HWND
- `GetClipboardOwner() == nullptr` now accepted if foreground window unchanged
- Eliminates 100% false rejection rate for Qt/IntelliJ IDEA/PyCharm

**Admin Window Detection (UIPI)**
- New `isTargetElevatedOverSelf()`: compares Token Integrity Levels
- Detects when target window runs elevated over FindWord
- Clear prompt: "目标窗口以管理员权限运行，系统拦截了自动取词。请先手动 Ctrl+C 复制单词后再按快捷键，或以管理员身份运行 FindWord。"
- No more silent failures or invalid keystroke injection

**Expanded Terminal Protection**
- Added: `mintty.exe` (Git Bash), `xshell.exe`, `securecrt.exe`, `windterm.exe`, `wezterm-gui.exe`, `alacritty.exe`, `tabby.exe`, `ttermpro.exe`
- Window class detection: `mintty`, `VirtualConsoleClass`
- Absolutely no Ctrl+C injection to terminals (prevents task interruption)

**UI Automation Enhancements**
- Priority: `CUIAutomation8` (Windows 11) with fallback to `CUIAutomation`
- Cross-process child window support: `selectionProcesses()` replaces single PID check
- Parent traversal depth: 10 → 32 layers (handles deep DOM trees)
- Whitespace filtering: `hasNonWhitespace()` checks for `iswspace`, `U+200B-U+200D`, `U+2060`, `U+FEFF`, `U+00AD`
- Empty selections no longer block Ctrl+C fallback
- Timeout: 250ms → 500ms (reduces cold-start failures)

**Smart Word Normalization**
- PDF ligature expansion: `ﬁ→fi`, `ﬂ→fl`, `ﬀ→ff`, `ﬃ→ffi`, `ﬄ→ffl`
- Hyphenation folding: `"approx-\r\n  imately"` → `"approximately"`
- Invisible character removal: `U+00AD`, `U+200B`, `U+200C`, `U+200D`, `U+2060`, `U+FEFF`
- Typographic unification: `'/'/'` → `'`, `‐/‑` → `-`
- Full-width punctuation boundary detection: `：；［］`

**Intelligent Lemmatization**
- Automatic stemming on dictionary miss (zero cost on exact match)
- Plural reduction: `retries` → `retry`, `translations` → `translation`
- Past tense: `queried` → `query`, `stopped` → `stop`
- Gerund: `configuring` → `configure`, `retrying` → `retry`
- Possessive: `user's` → `user`
- Hyphen merge: `inter-national` → `international`
- Comparative/superlative: `-er/-est/-ier/-iest` → base form
- Displays "原型 xxx" badge when lemma differs from query

**Multi-Screen & Foreground Tolerance**
- Popup positioning: uses selection `bounds` center for `MonitorFromPoint` (not mouse)
- Foreground validation: accepts same-process windows (WPS format bar, Word mini toolbar)
- Query rejection: null/settings/control windows filtered early

**Testing Expansion**
- `core_tests.cpp`: +24 checks (ligatures, whitespace, hyphenation, lemmatization)
- `capture_tests.cpp`: +26 checks (`CF_ENHMETAFILE`/`CF_PALETTE` preservation)
- Total: 155 automated checks (all passing)

## [0.3.4] - 2026-10-29

### Terminal Safety Fix

**MobaXterm Interrupt Prevention**
- Fixed: Ctrl+C injection causing task interruption in terminals
- Terminal detection: executable names (MobaXterm, PuTTY) and window classes (VirtualConsoleClass)
- Passive clipboard read: no keystroke injection, reads only text already copied by terminal
- Requires manual selection/copy before querying
- UIA still attempted first; passive read on UIA failure/timeout
- `copyFallback` setting continues to govern non-terminal applications

**Verification**
- 35/35 terminal capture tests passed
- Full regression: 110/110 checks passed

## [0.3.3] - 2026-10-19

### Clipboard Backup Improvements

**4K Screenshot Support**
- Increased backup limit: 64 MB → 128 MB
- Supports 3840×2160 32-bit screenshots with multiple formats (BITMAP/DIB/DIBV5)
- Short-term memory spike during large image backup (released immediately)

**Enhanced Failure Reporting**
- Specific rejection reasons: occupied, unsupported format, cannot read data, size limit, allocation failure, enumeration failure
- Clear error messages in popup (no silent failures)
- `GetLastError()` cleared before each clipboard operation (prevents stale error reporting)

**Testing**
- 29/29 clipboard preservation tests passed
- 145 total automated checks passed

## [0.3.2] - 2026-10-19

### Cross-Process PDF Support

**WPS PDF Copy Fix**
- Fixed: "检测到其他剪贴板写入" false positive
- Root cause: WPS foreground window (`wps.exe`) vs. clipboard owner (`wpspdf.exe`)
- Solution: Record all visible embedded child window PIDs before Ctrl+C
- Allow clipboard writes from any recorded process (not just exact PID match)
- Reject: same-EXE but non-embedded processes (security boundary)

**Verification**
- Real WPS PDF test: successfully queried "paraphrase" with phonetic/POS/translation
- 13/13 copy owner tests passed
- 135 total automated checks passed

## [0.3.1] - 2026-10-15

### Screenshot Clipboard Fix

**CF_BITMAP Support**
- Fixed: "无法安全保留剪贴板，已跳过复制取词" with screenshots
- Bitmap handle cloning: `CopyImage(HBITMAP, IMAGE_BITMAP, 0, 0, LR_COPYRETURNORG)`
- Proper ownership management: `DeleteObject` for unused handles, `SetClipboardData` transfers ownership
- 64 MB total backup limit (across all formats)
- Unsupported GDI formats still safely rejected

**Verification**
- 19/19 clipboard tests passed (including pixel-perfect bitmap restoration)
- 20 consecutive snapshot cycles: zero GDI object leaks
- 122 total automated checks passed

## [0.3.0] - 2026-10-14

### Auto-Startup & UI Improvements

**Auto-Startup Feature**
- Registry-based: `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
- Settings checkbox: "开机自启动（登录 Windows 后驻留托盘）"
- Absolute path with `--data-dir` argument (supports portable configurations)
- Clear failure reporting on registry write errors

**UIA Copy Fallback Fix**
- Fixed: Empty UIA selection did not trigger Ctrl+C fallback
- Now: Empty/unavailable UIA → attempts copy fallback (if enabled)

**Settings Window Improvements**
- Light background, blue primary buttons, white card sections
- File path and dictionary entry count display
- Byte-accurate import progress (0-100% based on CSV bytes read)
- 100% reported only after successful index replacement
- Failed imports preserve existing database

**Testing**
- 9/9 startup tests passed
- 110 total automated checks passed

## [0.2.0] - 2026-10-14

### Initial Public Release

**Core Features**
- Single-file native executable (~1.33 MB)
- SQLite-based dictionary with UTF-8 CSV import
- UI Automation text capture with Ctrl+C fallback
- Clipboard preservation (text, RTF, DIB, file lists)
- Non-intrusive popup (no focus steal, screen-edge aware)
- System tray resident with global hotkey (default F2)
- Settings dialog: hotkey configuration, copy fallback toggle, dictionary management

**Performance**
- Query median: 0.78 ms (398,703 entries)
- Idle CPU: 0%
- Idle private memory: 1.89 MB
- Import time: 1,235.86 ms for 398K entries

**Testing**
- 27/27 core tests
- 12/12 capture policy tests
- 24/24 integration tests
- Full manual verification with ECDICT large dictionary

---

## Version Numbering

FindWord uses semantic versioning:
- **Major**: Breaking changes to data formats or core behavior
- **Minor**: New features, UI overhauls, significant improvements
- **Patch**: Bug fixes, compatibility improvements

**Current stable**: 0.4.0 (Editorial Oxford UI)  
**Previous stable**: 0.3.5 (Compatibility & Lemmatization)
