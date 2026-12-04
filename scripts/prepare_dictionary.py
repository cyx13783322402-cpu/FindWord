"""Clean the pinned ECDICT dataset into FindWord's four-column UTF-8 CSV.

Uses SQLite staging for bounded memory. Source entries win over derived forms.
No definitions or pronunciations are invented.
"""
import csv
import hashlib
import json
import re
import sqlite3
from pathlib import Path
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / 'build/ecdict.csv'
OUTPUT = ROOT / 'dist/english_zh_large.csv'
STAGING = ROOT / 'build/prepared-words.sqlite'
WORD = re.compile(r"[a-z]+(?:[-'][a-z]+)*\Z")
HAN = re.compile(r'[\u3400-\u4dbf\u4e00-\u9fff]')
PART = re.compile(r'^(?:n|v|vt|vi|adj|adv|prep|pron|conj|interj|int|num|art|aux)\.')
INFLECTIONS = {'p': '过去式', 'd': '过去分词', 'i': '现在分词',
               '3': '第三人称单数', 'r': '比较级', 't': '最高级', 's': '复数'}


def word_key(text):
    text = text.strip().lower().replace('\u2019', "'")
    return text if len(text) <= 128 and WORD.fullmatch(text) else None


def rank_number(text):
    try:
        value = int(text or 0)
        return value if value > 0 else 10**9
    except ValueError:
        return 10**9


def translation(text):
    text = text.replace('\\r\\n', '\n').replace('\\n', '\n').replace('\r\n', '\n').strip()
    return '\n'.join(dict.fromkeys(line.strip() for line in text.splitlines() if line.strip()))


def pos_label(raw, meaning):
    if raw.strip():
        codes = [part.split(':', 1)[0].strip() for part in raw.split('/')]
        return ' / '.join(dict.fromkeys(code if code.endswith('.') else code + '.' for code in codes if code))
    parts = []
    for line in meaning.splitlines():
        match = PART.match(line)
        if match and match.group() not in parts:
            parts.append(match.group())
    return ' / '.join(parts)


def main():
    OUTPUT.parent.mkdir(exist_ok=True)
    commit = (ROOT / 'build/ecdict-source.txt').read_text().strip()
    license_url = f'https://raw.githubusercontent.com/skywind3000/ECDICT/{commit}/LICENSE'
    # Include the upstream license when redistributing the transformed database.
    license_text = urllib.request.urlopen(license_url, timeout=30).read().decode('utf-8')
    (ROOT / 'dist/ECDICT_LICENSE.txt').write_text(license_text, encoding='utf-8')
    db = sqlite3.connect(STAGING)
    db.executescript('PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; PRAGMA cache_size=-4096;'
                     'DROP TABLE IF EXISTS words; CREATE TABLE words('
                     'word TEXT PRIMARY KEY, translation TEXT, phonetic TEXT, pos TEXT,'
                     'common INTEGER, rank INTEGER, derived INTEGER) WITHOUT ROWID;')
    stats = dict(source_rows=0, invalid_headwords=0, no_chinese_translation=0,
                 oversized_fields=0, source_duplicates=0, derived_rows=0)
    with SOURCE.open(encoding='utf-8-sig', newline='') as handle:
        for row in csv.DictReader(handle):
            stats['source_rows'] += 1
            key = word_key(row['word'])
            if key is None:
                stats['invalid_headwords'] += 1
                continue
            meaning = translation(row['translation'])
            if not HAN.search(meaning):
                stats['no_chinese_translation'] += 1
                continue
            phonetic = row['phonetic'].strip()
            pos = pos_label(row['pos'], meaning)
            if len(meaning.encode('utf-8')) > 65536 or max(len(phonetic.encode('utf-8')), len(pos.encode('utf-8'))) > 2048:
                stats['oversized_fields'] += 1
                continue
            rank = min(rank_number(row['bnc']), rank_number(row['frq']))
            common = int(bool(row['tag'].strip()) or row['oxford'] == '1' or rank <= 50000 or rank_number(row['collins']) < 10**9)
            old = db.execute('SELECT translation,phonetic,pos,common,rank FROM words WHERE word=?', (key,)).fetchone()
            if old:
                stats['source_duplicates'] += 1
                merged = translation(old[0] + '\n' + meaning)
                if len(merged.encode('utf-8')) > 65536:
                    raise ValueError(f'Merged definition exceeds importer limit: {key}')
                db.execute('UPDATE words SET translation=?,phonetic=?,pos=?,common=?,rank=? WHERE word=?',
                           (merged, old[1] or phonetic, ' / '.join(dict.fromkeys((old[2] + ' / ' + pos).split(' / '))).strip(' /'), max(old[3], common), min(old[4], rank), key))
            else:
                db.execute('INSERT INTO words VALUES(?,?,?,?,?,?,0)', (key, meaning, phonetic, pos, common, rank))
    db.commit()
    stats['direct_entries'] = db.execute('SELECT count(*) FROM words').fetchone()[0]

    # Expand only forms explicitly supplied by ECDICT. Never construct forms by
    # adding English suffixes; irregular verbs and spellings remain source-backed.
    with SOURCE.open(encoding='utf-8-sig', newline='') as handle:
        for row in csv.DictReader(handle):
            base = word_key(row['word'])
            if not base or not row['exchange']:
                continue
            original = db.execute('SELECT translation,pos,common,rank FROM words WHERE word=? AND derived=0', (base,)).fetchone()
            if not original:
                continue
            forms = {}
            for item in row['exchange'].split('/'):
                code, sep, values = item.partition(':')
                if not sep or code not in INFLECTIONS:
                    continue
                for spelling in values.split(','):
                    form = word_key(spelling)
                    if form and form != base:
                        forms.setdefault(form, []).append(INFLECTIONS[code])
            for form, labels in forms.items():
                meaning = '【' + base + ' 的' + ' / '.join(dict.fromkeys(labels)) + '】\n' + original[0]
                if len(meaning.encode('utf-8')) > 65536:
                    continue
                result = db.execute('INSERT OR IGNORE INTO words VALUES(?,?,?,?,?,?,1)',
                                    (form, meaning, '', original[1], original[2], original[3]))
                stats['derived_rows'] += result.rowcount
    db.commit()
    stats['entries'] = db.execute('SELECT count(*) FROM words').fetchone()[0]
    stats['common_marked_entries'] = db.execute('SELECT count(*) FROM words WHERE common=1').fetchone()[0]
    stats['with_phonetic'] = db.execute("SELECT count(*) FROM words WHERE phonetic<>''").fetchone()[0]
    stats['with_pos'] = db.execute("SELECT count(*) FROM words WHERE pos<>''").fetchone()[0]

    with OUTPUT.open('w', encoding='utf-8-sig', newline='') as handle:
        writer = csv.writer(handle, lineterminator='\r\n')
        writer.writerow(['word', 'translation', 'phonetic', 'pos'])
        for record in db.execute('SELECT word,translation,phonetic,pos FROM words ORDER BY common DESC,rank ASC,word ASC'):
            writer.writerow(record)
    db.close()

    # Independently reopen the final CSV, validate shape/encoding/unique keys and
    # dictionary coverage. Embedded newlines are valid quoted CSV fields.
    seen = set()
    wanted = {'hello', 'the', 'a', 'be', 'computer', 'function', 'return', 'manual',
              'command', 'option', 'directory', 'filesystem', 'variable', 'pointer',
              'integer', 'string', 'process', 'thread', 'memory', 'compile', 'debug',
              'kernel', 'permission', 'arguments', 'functions', 'files', 'running'}
    checked = {}
    with OUTPUT.open(encoding='utf-8-sig', newline='') as handle:
        reader = csv.DictReader(handle, strict=True)
        assert reader.fieldnames == ['word', 'translation', 'phonetic', 'pos']
        for row in reader:
            assert None not in row and all(value is not None for value in row.values())
            key = row['word']
            assert key == word_key(key) and key not in seen
            assert HAN.search(row['translation']) and '\x00' not in ''.join(row.values())
            assert len(row['translation'].encode('utf-8')) <= 65536
            seen.add(key)
            if key in wanted:
                checked[key] = row['translation']
    assert len(seen) == stats['entries']
    assert wanted <= seen, f'Missing coverage: {wanted-seen}'
    stats.update(verified_rows=len(seen), source_commit=commit,
                 source_sha256=hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
                 output_bytes=OUTPUT.stat().st_size,
                 output_sha256=hashlib.sha256(OUTPUT.read_bytes()).hexdigest(),
                 coverage_words=sorted(checked))
    (ROOT / 'build/dictionary-stats.json').write_text(json.dumps(stats, ensure_ascii=False, indent=2), encoding='utf-8')
    # A small validation fixture for Artifact Tool's independent CSV parser.
    with (ROOT / 'build/dictionary-check.csv').open('w', encoding='utf-8', newline='') as handle:
        writer = csv.writer(handle)
        writer.writerow(['word', 'translation', 'phonetic', 'pos'])
        for key in sorted(checked):
            writer.writerow([key, checked[key], '', ''])
    print(json.dumps(stats, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
