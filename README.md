# FindWord · 轻量级 Windows 离线划词英汉词典

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows%2010%2F11-blue.svg)]()
[![Language: C++17](https://img.shields.io/badge/Language-C%2B%2B17-orange.svg)]()

**单文件原生 EXE，零运行时依赖，完全离线，Editorial 牛津书卷风 UI**

FindWord 是一款专为 Windows 打造的极简离线英汉词典工具，采用 C++17 / Win32 / SQLite 单文件静态编译架构，提供优雅的 Editorial 牛津书卷风界面与智能划词查询体验。

**Windows 下载**　[下载 v0.4.1 便携版 ZIP（含词库）](../../releases/download/v0.4.1/FindWord-0.4.1-Portable.zip) · [安装、侧键设置与旧版升级指南](docs/MOUSE_BUTTONS.md)

**第一次用鼠标查词**　解压后双击 `Start-FindWord.cmd`。右键任务栏右下角的 FindWord 托盘图标 → **快捷键设置** → **鼠标侧键**，选“后退侧键”或“前进侧键”，再点 **保存设置**。现在选中 `hello`，按刚绑定的侧键即可看到释义。默认快捷键 F2 也可使用。

---

## ✨ 核心亮点

### 🚀 极致轻量极速
- **单文件约 1.45 MB**：纯原生 EXE，零运行时依赖，完全离线无需联网
- **查询中位数 0.91 ms**：40 万级词条 SQLite WITHOUT ROWID 索引，P95 延迟 1.23 ms
- **托盘静置 0% CPU**：事件驱动架构，私有内存仅 1.69 MB

### 🎨 Editorial 牛津书卷风 UI
- **Windows 11 DWM 原生圆角**：硬件加速柔和投影与沉浸式边框
- **暖米羊皮纸配色**：象牙白卡片底（`#FCFBF8`）+ 牛津墨绿书签（`#1F6E58`）
- **Georgia 衬线词头**：纯正牛津辞书感，三色胶囊徽章（音标/原型/词性）
- **立体键帽快捷键**：丝滑胶囊开关 + 3D 录制框，GDI+ 全双缓冲抗锯齿

### 🎯 高可靠智能取词
- **UI Automation 独立子进程**：500ms 超时隔离，防卡死，穿透内嵌子窗口与深层 DOM
- **硬件扫描码 Ctrl+C 回退**：两阶段 SendInput + 修饰键等待，可靠复制成功
- **完整剪贴板支持**：文本、RTF、4K 截图、`CF_ENHMETAFILE`（Word/Excel/WPS 图表）、调色板无损备份与恢复（128 MB 上限）

### 🛡️ 终端与高权限安全防护
- **自动识别终端窗口**：MobaXterm、Windows Terminal、Git Bash (mintty)、PuTTY、Xshell、WindTerm、WezTerm、Alacritty 等，绝不误注入 Ctrl+C 中断进程
- **智能检测管理员窗口**：UIPI 隔离识别，提示手动复制或提权运行，不发送无效按键

### 📖 学术阅读与智能词形还原
- **PDF 连字展开**：自动识别 `ﬁ/ﬂ/ﬀ/ﬃ/ﬄ` 并转换为标准字母
- **跨行断词合并**：`"approx-\n imately"` → `"approximately"`，论文阅读无障碍
- **零宽隐形字符过滤**：剔除 `U+200B-U+200D`、`U+FEFF`、`U+00AD` 等排版残留
- **英语词形还原**：复数/过去式/分词/所有格自动还原词根（`retries` → `retry`），标注原型徽章

---

## 🚀 快速开始

### 下载与安装

#### 方式一：便携版（推荐）
1. 下载 [FindWord-0.4.1-Portable.zip](../../releases/download/v0.4.1/FindWord-0.4.1-Portable.zip)
2. 解压到任意目录（需写入权限）
3. 双击 `Start-FindWord.cmd` 启动（已内置词库，开箱即用）
4. 程序驻留系统托盘，选中英文单词按 F2 查词

#### 方式二：单文件 EXE
1. 下载 [FindWord.exe](../../releases/download/v0.4.1/FindWord.exe)
2. 首次启动右键托盘图标 → 词库管理 → 导入词库…
3. 可选择：
   - 使用项目提供的 `examples/sample_dictionary.csv`（33 个常用开发词汇）
   - 下载 [ECDICT](https://github.com/skywind3000/ECDICT) 完整词库（398,703 词条）
   - 使用自定义 UTF-8 CSV 词库（格式：`word,translation,phonetic,pos`）

### 基本使用

1. **查词**：选中英文单词，按快捷键（默认 F2），或按已绑定的鼠标侧键
2. **关闭浮窗**：Esc 键或点击浮窗外部
3. **打开设置**：右键托盘图标 → 快捷键设置
4. **修改快捷键**：设置窗口 → 点击快捷键输入框 → 按下新组合 → 保存设置
5. **鼠标侧键查词**：右键托盘图标 → 快捷键设置 → 鼠标侧键，选择“后退侧键（XButton1）”或“前进侧键（XButton2）”，然后点击“保存设置”。默认关闭。启用后，选定侧键用于查词，另一枚侧键仍可导航。选择“关闭”并保存即可恢复原用途。
6. **开机自启动**：设置窗口 → 勾选"开机自启动" → 保存设置
7. **退出程序**：右键托盘图标 → 退出

---

## 📁 项目结构

```
FindWord/
├── src/                      # 源代码
│   ├── app.cpp              # 主程序入口与查询调度
│   ├── capture.cpp/h        # UIA 取词 + 剪贴板备份
│   ├── core.cpp/h           # 词库核心（SQLite + 词形还原）
│   ├── popup.cpp/h          # Editorial 风格悬浮窗
│   ├── settings_view.cpp/h  # 设置中心界面
│   ├── startup.cpp/h        # 开机自启动注册表
│   ├── editorial.h          # Editorial Oxford 色彩与工具
│   └── app.rc               # 资源文件（版本信息、图标）
├── tests/                    # 自动化测试套件（155+ 检查项）
│   ├── core_tests.cpp       # 词库归一化与词形还原测试
│   ├── capture_tests.cpp    # 剪贴板多格式备份恢复测试
│   ├── capture_policy_tests.cpp  # 选区校验规则测试
│   ├── copy_owner_tests.cpp      # 跨进程剪贴板所有者验证
│   ├── terminal_capture_tests.cpp # 终端安全与高权限检测
│   ├── startup_tests.cpp         # 开机启动注册表测试
│   ├── integration.cpp           # 完整桌面集成测试
│   └── benchmark.cpp             # 性能基准测试
├── vendor/                   # 第三方依赖
│   ├── sqlite3.c            # SQLite 3 amalgamation
│   └── sqlite3.h
├── scripts/                  # 构建与打包脚本
│   ├── make_icon.py         # 图标生成
│   ├── prepare_dictionary.py # 词库预处理
│   └── package_portable.py  # 便携版打包
├── docs/                     # 工程文档
│   ├── ARCHITECTURE.md      # 系统架构设计
│   ├── CHANGELOG.md         # 版本演进日志
│   └── TESTING.md           # 测试指南与性能基准
├── examples/                 # 示例文件
│   └── sample_dictionary.csv # 示例词库（33 词）
├── build.cmd                 # 一键构建脚本
├── .gitignore               # Git 忽略规则
├── .gitattributes           # Git 换行符配置
├── LICENSE                   # MIT 许可证
└── README.md                 # 本文件
```

**注**：`dist/` 和 `releases/` 目录包含编译产物和发布包，不纳入版本控制（通过 GitHub Releases 分发）。

---

## 🛠️ 源码构建

### 环境要求
- **操作系统**：Windows 10/11 x64
- **编译器**：MSVC（Visual Studio 2019+ 或 Build Tools）
- **工具链**：Developer Command Prompt for VS

### 一键构建

```cmd
# 克隆仓库
git clone https://github.com/cyx13783322402-cpu/FindWord.git
cd FindWord

# 编译主程序（生成 dist/FindWord.exe）
build.cmd

# 编译所有测试套件
cd tests
for %f in (build_*.cmd) do call %f
cd ..

# 运行完整测试矩阵（155+ 检查项）
build\core_tests.exe
build\capture_policy_tests.exe
build\capture_tests.exe
build\copy_owner_tests.exe
build\terminal_capture_tests.exe
build\startup_tests.exe
build\integration.exe

# 性能基准测试
build\benchmark.exe
```

### 编译器参数

```batch
/std:c++17        # C++17 标准
/O2               # 最大速度优化
/MT               # 静态 CRT 链接
/W4               # 警告等级 4（零警告）
/utf-8            # UTF-8 源文件编码
/DNOMINMAX        # 禁用 min/max 宏（兼容 GDI+）
/DUNICODE         # Unicode 字符集
```

### 链接库

```
user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib
comctl32.lib comdlg32.lib uiautomationcore.lib psapi.lib
advapi32.lib gdiplus.lib dwmapi.lib
```

**注**：`gdiplus.lib` 和 `dwmapi.lib` 通过 `#pragma comment(lib, ...)` 自动链接。

---

## 🧪 自动化测试

FindWord 维护 **155+ 项自动化检查**，覆盖核心功能、边界条件与性能基准。

### 测试矩阵

| 测试套件 | 检查项 | 覆盖范围 |
|---------|-------|---------|
| `core_tests` | 52 | 词库归一化、PDF 连字/断词、词形还原、SQLite 导入 |
| `capture_policy_tests` | 12 | 选区校验规则、多词/密码字段拒绝 |
| `capture_tests` | 41 | 剪贴板多格式备份（文本/RTF/位图/图元/调色板） |
| `copy_owner_tests` | 13 | 跨进程剪贴板所有者验证（WPS PDF 场景） |
| `terminal_capture_tests` | 35 | 终端安全、高权限检测、被动读取 |
| `startup_tests` | 9 | 开机启动注册表操作 |
| `integration` | 78 | 完整桌面自动化（键盘快捷键、鼠标侧键及导航透传、设置、查询、浮窗） |

**详见**：[docs/TESTING.md](docs/TESTING.md)

### 性能基准

**词库查询**（398,703 词条）：
- **中位数**：0.91 ms
- **P95**：1.23 ms
- **P99**：<1.5 ms

**资源占用**（托盘静置）：
- **CPU**：0%
- **私有内存**：1.69 MB
- **工作集**：9.51 MB

**端到端延迟**：
- **热键 → 浮窗显示**：106-138 ms（包含 UIA + 渲染）

---

## 🔒 隐私与安全

### 100% 本地 · 零上传
- 所有词库查询在本地 SQLite 数据库完成
- 不联网、不上传任何剪贴板或选词数据
- 不包含任何遥测、分析或外部 API 调用
- 配置与词库存储于 `%LOCALAPPDATA%\FindWord`，完全受用户控制

### 安全设计
- **UIA 沙箱隔离**：短命子进程 500ms 超时，主进程免疫 UIA 提供者崩溃
- **终端安全防护**：硬编码终端检测清单，绝不发送 Ctrl+C 到终端窗口
- **UIPI 检测**：识别高权限窗口并拒绝盲目按键注入，提示用户手动操作
- **剪贴板完整性**：序列号与所有者并发验证，拒绝覆盖其他程序的复制内容
- **GDI 对象管理**：RAII 生命周期，自动化测试验证零泄漏

### 兼容性承诺
- **支持的文本源**：原生控件、现代浏览器（Chrome/Edge）、Office/WPS、VS Code、Electron 应用
- **已知限制**：DRM 保护 PDF、OCR 图片文字、部分终端需手动复制
- **平台支持**：Windows 11（完整功能）、Windows 10（优雅降级）

---

## 📄 许可证

本项目采用 [MIT License](LICENSE) 开源。

### 第三方组件
- **SQLite**：Public Domain（公有领域软件）
- **ECDICT 词库**：MIT License（见 `dist/ECDICT_LICENSE.txt`）

---

## 🙏 致谢

**设计灵感来源**：
- 牛津英语词典（Oxford English Dictionary）的经典排版
- Editorial iOS 应用的温润配色
- Windows 11 Fluent Design 的现代圆角与投影

**技术栈**：
- [SQLite](https://www.sqlite.org) - 嵌入式数据库引擎
- [ECDICT](https://github.com/skywind3000/ECDICT) - 开源英汉词库

---

## 📮 反馈与贡献

欢迎提交 Issue 报告 Bug 或建议新功能！

**常见问题优先查阅**：
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) - 系统架构设计
- [docs/CHANGELOG.md](docs/CHANGELOG.md) - 版本演进历史
- [docs/TESTING.md](docs/TESTING.md) - 测试指南与基准

**贡献指南**：
1. Fork 本仓库
2. 创建特性分支（`git checkout -b feature/AmazingFeature`）
3. 提交更改（`git commit -m 'Add some AmazingFeature'`）
4. 推送到分支（`git push origin feature/AmazingFeature`）
5. 开启 Pull Request

---

**FindWord 0.4.1** - 传承牛津书卷气质，书写本地词典新篇章

_Made with ❤️ for English learners and developers_
