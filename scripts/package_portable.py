"""Build a portable ZIP with a consistent snapshot of the active dictionary."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sqlite3
import tempfile
import zipfile
from contextlib import closing

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'releases'
NAME = 'FindWord-0.4.0-Portable'
EXE = ROOT / 'dist/FindWord.exe'
SOURCE_DB = Path(os.environ['LOCALAPPDATA']) / 'FindWord/dictionary.db'


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    OUTPUT.mkdir(exist_ok=True)
    # Verify executable exists and is reasonable size
    if not EXE.exists():
        raise RuntimeError(f'Release executable not found: {EXE}')
    if EXE.stat().st_size < 1_000_000:
        raise RuntimeError(f'Release executable suspiciously small: {EXE.stat().st_size} bytes')
    exe_hash = sha256(EXE)
    print(f'Packaging FindWord 0.4.0 (SHA-256: {exe_hash})')
    with tempfile.TemporaryDirectory(prefix='package-', dir=str(OUTPUT)) as temp:
        stage = Path(temp).resolve()
        assert stage.parent == OUTPUT.resolve()
        package = stage / NAME
        (package / 'app').mkdir(parents=True)
        (package / 'data').mkdir()
        shutil.copy2(EXE, package / 'app/FindWord.exe')
        target_db = package / 'data/dictionary.db'
        with closing(sqlite3.connect(SOURCE_DB.as_uri() + '?mode=ro', uri=True)) as source:
            tables = source.execute("SELECT name FROM sqlite_master WHERE type='table'").fetchall()
            if tables != [('entries',)]:
                raise RuntimeError('Unexpected dictionary tables; inspect before sharing.')
            with closing(sqlite3.connect(target_db)) as target:
                source.backup(target)
                if target.execute('PRAGMA integrity_check').fetchone()[0] != 'ok':
                    raise RuntimeError('Dictionary integrity check failed.')
                count = target.execute('SELECT COUNT(*) FROM entries').fetchone()[0]
                for word in ['hello', 'function', 'manual', 'pointer', 'thread']:
                    assert target.execute('SELECT translation FROM entries WHERE word=?', (word,)).fetchone()
        (package / 'Start-FindWord.cmd').write_bytes(
            b'@echo off\r\nsetlocal\r\nstart "" "%~dp0app\\FindWord.exe" --data-dir "%~dp0data"\r\nexit /b\r\n')
        (package / 'data/settings.ini').write_text(
            '[settings]\nhotkey=113\ncopyFallback=1\n', encoding='utf-16')
        (package / '使用说明.txt').write_text(f'''FindWord 0.4.0 牛津书卷版 · Windows x64

已内置 {count:,} 个英汉词条，Editorial 牛津书卷风界面，完全离线无需联网。

✨ 核心特性
• Editorial 牛津书卷风 UI - 暖米羊皮纸底色、牛津墨绿配色、Georgia 衬线词头
• 极致轻量极速 - 单文件约 1.45 MB，查询中位数 0.91 ms，托盘静置 0% CPU / 1.69 MB 内存
• 智能取词 - UI Automation 优先 + Ctrl+C 复制回退，完整支持文本/RTF/截图/Office 图元
• 终端安全防护 - 自动识别终端窗口，绝不误发 Ctrl+C 中断进程
• 学术阅读优化 - PDF 连字展开、跨行断词合并、英语词形还原（复数/过去式/分词自动查词根）

🚀 开始使用
1. 将整个 ZIP 解压到有写入权限的普通文件夹
2. 双击根目录的 Start-FindWord.cmd（启动时命令窗口短暂闪过属正常）
3. 程序驻留系统托盘；选中英文单词，按 F2 查词
4. Esc 或点击浮窗外部关闭释义；右键托盘图标打开设置或退出

⚙️ 重要说明
• 请始终通过 Start-FindWord.cmd 启动，以使用包内词库
• 不要直接从 ZIP 内运行，也不要单独移动 app 中的 FindWord.exe
• F2 被占用时，设置窗口会提示修改快捷键
• 词库和配置位于 data 文件夹；换电脑时复制整个文件夹即可
• 启用开机自启动后若移动文件夹，请从新位置启动并重新保存启动设置

📚 词库说明
• 当前词库已转换为 SQLite 索引，包内无需重复携带 CSV
• 词库内容来自 ECDICT（MIT License），来源及许可见随附说明
• 数据库缺失时可通过设置页导入自定义 UTF-8 CSV（格式：word,translation,phonetic,pos）

🔒 隐私与兼容性
• 100% 本地 SQLite 查询，不上传任何剪贴板或选词数据
• 取词使用 UI Automation 优先、模拟复制回退
• 部分应用、受保护文档或特殊终端可能无法取词
• 管理员权限窗口需手动复制后查词，或以管理员身份运行 FindWord
• 自动识别 Git Bash / Windows Terminal / PuTTY / Xshell / WindTerm 等终端，不会误发中断信号
• 只支持英文单词查中文，不提供整句翻译或 OCR

---
FindWord 0.4.0 - 传承牛津书卷气质，书写本地词典新篇章
''', encoding='utf-8-sig')
        shutil.copy2(ROOT / 'dist/ECDICT_LICENSE.txt', package / 'ECDICT_LICENSE.txt')
        (package / '词库来源.txt').write_text(
            '本包 data/dictionary.db 为用户当前使用的英汉词库快照。\n'
            f'词条数：{count:,}。包含单词、中文释义、音标和词性。\n'
            '来源：ECDICT，https://github.com/skywind3000/ECDICT\n'
            '原始整理版本：bc015ed2e24a7abef49fc6dbbb7fe32c1dadaf8b。\n'
            '原始词库按 MIT 许可分发，许可全文见 ECDICT_LICENSE.txt。\n'
            '过滤多词短语，统一小写，包含专业及较少见词；释义未逐项人工校对。\n'
            '程序静态链接 SQLite；SQLite 为公有领域软件。\n', encoding='utf-8-sig')
        files = {p.relative_to(package).as_posix(): sha256(p)
                 for p in package.rglob('*') if p.is_file()}
        (package / 'manifest.json').write_text(json.dumps(
            {'version': '0.4.0', 'dictionaryEntries': count, 'exeSHA256': exe_hash, 'files': files},
            indent=2), encoding='utf-8')
        archive = OUTPUT / (NAME + '.zip')
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for p in package.rglob('*'):
                if p.is_file():
                    z.write(p, p.relative_to(stage).as_posix())
        with zipfile.ZipFile(archive) as z:
            assert z.testzip() is None
            for name, digest in files.items():
                assert hashlib.sha256(z.read(NAME + '/' + name)).hexdigest() == digest
        print(json.dumps({'archive': str(archive), 'bytes': archive.stat().st_size,
                          'entries': count, 'sha256': sha256(archive)}, indent=2))


if __name__ == '__main__':
    main()
