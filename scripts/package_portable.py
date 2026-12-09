"""Build the Windows portable ZIP using the dictionary shipped in FindWord v0.4.0."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sqlite3
import tempfile
import zipfile
from contextlib import closing

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'releases'
VERSION = '0.4.1'
NAME = f'FindWord-{VERSION}-Portable'
# Keep the public release's ECDICT attribution tied to the verified input files.
DICTIONARY_SHA256 = '42a0c001347a20b68b28088e5b7eb4540c14114eb5815dfc876d347d03670fa5'
DICTIONARY_LICENSE_SHA256 = '94aa2a1f6a17dc1adf325074026a2b39299b36feb263691cfe7a40f239e09906'


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, default=ROOT / 'dist/FindWord.exe',
                        help='release executable (default: dist/FindWord.exe)')
    parser.add_argument('--dictionary', required=True, type=Path,
                        help='data/dictionary.db from the public FindWord v0.4.0 portable ZIP')
    parser.add_argument('--dictionary-license', required=True, type=Path,
                        help='ECDICT_LICENSE.txt from the same ZIP')
    args = parser.parse_args()
    OUTPUT.mkdir(exist_ok=True)
    if not args.exe.is_file() or args.exe.stat().st_size < 1_000_000:
        parser.error(f'Expected a release executable at {args.exe}')
    with tempfile.TemporaryDirectory(prefix='package-', dir=str(OUTPUT)) as temp:
        stage = Path(temp).resolve()
        package = stage / NAME
        (package / 'app').mkdir(parents=True)
        (package / 'data').mkdir()
        target_exe = package / 'app/FindWord.exe'
        shutil.copy2(args.exe, target_exe)
        exe_hash = sha256(target_exe)
        target_db = package / 'data/dictionary.db'
        target_license = package / 'ECDICT_LICENSE.txt'
        for src, dest, expected in [(args.dictionary, target_db, DICTIONARY_SHA256),
                                    (args.dictionary_license, target_license, DICTIONARY_LICENSE_SHA256)]:
            shutil.copyfile(src, dest)
            if sha256(dest) != expected:
                raise ValueError(f'{src}: SHA-256 differs from the public v0.4.0 release.')
        with closing(sqlite3.connect(target_db.as_uri() + '?mode=ro&immutable=1', uri=True)) as db:
            if db.execute('PRAGMA integrity_check').fetchone()[0] != 'ok':
                raise RuntimeError('Dictionary integrity check failed.')
            count = db.execute('SELECT COUNT(*) FROM entries').fetchone()[0]
        (package / 'Start-FindWord.cmd').write_bytes(
            b'@echo off\r\nsetlocal\r\nstart "" "%~dp0app\\FindWord.exe" --data-dir "%~dp0data"\r\nexit /b\r\n')
        (package / 'data/settings.ini').write_text(
            '[settings]\nhotkey=113\ncopyFallback=1\nmouseButton=0\n', encoding='utf-16')
        (package / '使用说明.txt').write_text(f'''FindWord {VERSION} 便携版 · Windows x64

已内置 {count:,} 个英汉词条，Editorial 牛津书卷风界面，完全离线无需联网。

开始使用
1. 将整个 ZIP 解压到有写入权限的普通文件夹
2. 双击根目录的 Start-FindWord.cmd（启动时命令窗口短暂闪过属正常）
3. 选中一个英文单词，例如 hello，按 F2 显示释义
4. 按 Esc 或点击浮窗外部关闭释义。FindWord 图标在任务栏右下角的系统托盘，可展开隐藏图标查找

设置鼠标侧键查词
1. 右键 FindWord 托盘图标，选择“快捷键设置”
2. 在“鼠标侧键”下拉框中选择“后退侧键（XButton1）”或“前进侧键（XButton2）”
3. 点击“保存设置”，关闭设置窗口。选中 hello 后按刚绑定的侧键即可查看释义
4. 绑定的侧键会接管原有的浏览器导航功能，另一枚侧键和键盘快捷键仍可使用
5. 要恢复该侧键的导航功能，在下拉框中选择“关闭（默认）”并保存。侧键初始为关闭

从旧便携版升级并保留词库与设置
1. 右键旧版托盘图标，选择“退出”
2. 将新版 ZIP 解压到另一个文件夹，备份旧版的 data 文件夹
3. 将新版 app 文件夹中的 FindWord.exe 复制到旧版 app 文件夹，替换同名文件
4. 双击旧版文件夹中的 Start-FindWord.cmd 启动，即可继续使用原来的词库和设置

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

''', encoding='utf-8-sig')
        shutil.copyfile(ROOT / 'LICENSE', package / 'LICENSE')
        (package / '词库来源.txt').write_text(
            '本包沿用 FindWord v0.4.0 公开便携版内附的 ECDICT 词库。\n'
            f'词条数：{count:,}。包含单词、中文释义、音标和词性。\n'
            '来源：ECDICT，https://github.com/skywind3000/ECDICT\n'
            '原始整理版本：bc015ed2e24a7abef49fc6dbbb7fe32c1dadaf8b。\n'
            '原始词库按 MIT 许可分发，许可全文见 ECDICT_LICENSE.txt。\n'
            '过滤多词短语，统一小写，包含专业及较少见词；释义未逐项人工校对。\n'
            '程序静态链接 SQLite；SQLite 为公有领域软件。\n', encoding='utf-8-sig')
        files = {p.relative_to(package).as_posix(): sha256(p)
                 for p in package.rglob('*') if p.is_file()}
        (package / 'manifest.json').write_text(json.dumps(
            {'version': VERSION, 'dictionaryEntries': count, 'exeSHA256': exe_hash, 'files': files},
            indent=2), encoding='utf-8')
        archive = OUTPUT / (NAME + '.zip')
        staged_archive = stage / archive.name
        with zipfile.ZipFile(staged_archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for p in package.rglob('*'):
                if p.is_file():
                    z.write(p, p.relative_to(stage).as_posix())
        with zipfile.ZipFile(staged_archive) as z:
            bad_member = z.testzip()
            if bad_member:
                raise RuntimeError(f'ZIP integrity check failed: {bad_member}')
            for name, digest in files.items():
                if hashlib.sha256(z.read(NAME + '/' + name)).hexdigest() != digest:
                    raise RuntimeError(f'ZIP member hash mismatch: {name}')
        staged_archive.replace(archive)
        print(json.dumps({'archive': str(archive), 'bytes': archive.stat().st_size,
                          'entries': count, 'sha256': sha256(archive)}, indent=2))


if __name__ == '__main__':
    main()
