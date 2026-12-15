"""Independent WSL audit. No .bat execution: interpret supported lines, stub child stages."""
import hashlib
import json
import ntpath
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path.cwd()
Q = ROOT / '.qa-selftest'
BASE = 'ef01505be635e2c5560b57ca3993f0028d1475a6'
HEAD = '04482d7c191908af3df3535a5b141d31bdf8e2d8'
REPORT = ROOT / 'Tools/SelfTestReport.py'
INPUT = Q / 'inputs'
CAM = b"PASS  The camera never sits inside a character or draws the viewer's own body  -- checked every frame"
DIR = object()
DENIED = object()

def git(*args):
    return subprocess.check_output(['git', *args], timeout=5)

def hash_bytes(data):
    return hashlib.sha256(data).hexdigest()

def put(path, data, stale=False):
    if data is None:
        return
    if data is DIR:
        path.mkdir()
    elif data is DENIED:
        path.write_bytes(b'a')
        path.chmod(0)
    else:
        path.write_bytes(data)
    if stale:
        os.utime(path, (946684800, 946684800))

def validate(path, script=REPORT):
    run = subprocess.run([sys.executable, '-I', '-B', str(script), str(path)],
                         capture_output=True, text=True, timeout=4)
    assert not run.stderr, run.stderr
    return run.returncode, run.stdout.rstrip('\n')

def model(text, rooted, work, *, old=None, lock=False, build=0, editor=0,
          built=None, emitted=None, python=True):
    # All writes are to one WSL fixture. All Windows paths are strings only.
    path = work / 'SelfTest.txt'
    if path.is_dir():
        path.rmdir()
    else:
        path.unlink(missing_ok=True)
    put(path, old, stale=True)
    tool = rooted + r'\Tools' + '\\'
    user = r'C:\QA User (x86)'
    ue = user + r'\Epic Games\UE_5.8'
    logs = ntpath.normpath(tool + r'..\Saved\Logs')
    full = logs + r'\SelfTest.txt'
    logfile = logs + r'\SelfTestRun.log'
    pyexe = ue + r'\Engine\Binaries\ThirdParty\Python3\Win64\python.exe'
    stage = []
    log = []
    env = {'USERPROFILE': user}
    exists = lambda s: (ntpath.normpath(s) == logs or (ntpath.normpath(s) == full and path.exists()) or (s == pyexe and python))
    lines = text.splitlines()
    labels = {line: i for i, line in enumerate(lines) if line.startswith(':')}
    err = 0
    ip = 0
    for _ in range(90):
        if ip >= len(lines):
            return err, stage, log
        raw = lines[ip]
        ip += 1
        if raw.startswith(('rem ', '@', ':')):
            continue
        line = raw.replace('%~dp0', tool)
        line = re.sub(r'%([A-Z]+)%', lambda m: str(err) if m[1] == 'ERRORLEVEL' else env[m[1]], line)
        if line in ('setlocal', 'endlocal'):
            continue
        m = re.fullmatch(r'endlocal & exit /b (-?\d+)', line)
        if m:
            return int(m[1]), stage, log
        m = re.fullmatch(r'if (not )?exist "([^"]+)" (.+)', line)
        if m:
            if bool(m[1]) == exists(m[2]):
                continue
            line = m[3]
        m = re.fullmatch(r'if (not )?"([^"]*)"=="([^"]*)" (.+)', line)
        if m:
            if bool(m[1]) == (m[2] == m[3]):
                continue
            line = m[4]
        m = re.fullmatch(r'set "([A-Z]+)=(.*)"', line)
        if m:
            env[m[1]] = m[2]
            continue
        if line.startswith('goto '):
            ip = labels[line[5:]] + 1
            continue
        m = re.fullmatch(r'del "([^"]+)"', line)
        if m:
            assert ntpath.normpath(m[1]) == full
            if not lock and not path.is_dir():
                path.unlink()
            continue
        m = re.fullmatch(r'echo (.*?) ?(>>|>) "([^"]+)"', line)
        if m:
            assert ntpath.normpath(m[3]) == logfile
            if m[2] == '>':
                log.clear()
            log.append(m[1] + ' ')
            continue
        cmd, sep, destination = line.partition(' >> ')
        assert sep and destination.endswith(' 2>&1') and ntpath.normpath(destination[1:-6]) == logfile, line
        expected_proj = ntpath.normpath(tool + r'..\Shieldbreak.uproject')
        if cmd.startswith('call '):
            m = re.fullmatch(r'call "([^"]+)" ShieldbreakEditor Win64 Development -Project="([^"]+)" -WaitMutex -NoHotReload', cmd)
            assert m and m[1] == ue + r'\Engine\Build\BatchFiles\Build.bat' and ntpath.normpath(m[2]) == expected_proj, cmd
            stage.append('build')
            assert built is None or not path.exists()
            put(path, built, stale=True)
            err = build
        elif 'UnrealEditor.exe' in cmd:
            m = re.fullmatch(r'"([^"]+)" "([^"]+)" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest', cmd)
            assert m and m[1] == ue + r'\Engine\Binaries\Win64\UnrealEditor.exe' and ntpath.normpath(m[2]) == expected_proj, cmd
            stage.append('editor')
            if emitted is not None:
                put(path, emitted)
            err = editor
        else:
            m = re.fullmatch(r'"([^"]+)" -I -B "([^"]+)" "([^"]+)"', cmd)
            assert m and m[1] == pyexe and m[2] == tool + 'SelfTestReport.py' and ntpath.normpath(m[3]) == full, cmd
            stage.append('validator')
            err, msg = validate(path) if python else (9009, 'interpreter missing')
            log.append(msg)
    raise AssertionError('model exceeded step bound')


def main(work):
    assert git('rev-parse', 'HEAD').decode().strip() == HEAD
    base = git('show', BASE + ':Tools/SelfTest.bat')
    head = (ROOT / 'Tools/SelfTest.bat').read_bytes()
    assert head == git('show', HEAD + ':Tools/SelfTest.bat')
    assert REPORT.read_bytes() == git('show', HEAD + ':Tools/SelfTestReport.py')
    print('base', BASE, hash_bytes(base), 'head', HEAD, 'bat', hash_bytes(head), 'validator', hash_bytes(REPORT.read_bytes()))
    witness = [json.loads(line) for line in (INPUT / 'witness.jsonl').read_text().splitlines()]
    assert len(witness) == 6
    good, fail, filt = ((INPUT / name).read_bytes() for name in ('passed.txt', 'failed.txt', 'filtered.txt'))
    for idx, data in [(0, fail), (1, good), (3, filt), (4, good)]:
        assert hash_bytes(data) == witness[idx]['sha256']
        assert data.splitlines()[-1].decode() == witness[idx]['result']
    rows = good.splitlines()
    assert rows[-2] == CAM
    p = sum(row.startswith(b'PASS  ') for row in rows)
    assert p == witness[1]['passed']
    result = lambda passes, fails: b'RESULT %d passed, %d failed' % (passes, fails)
    pack = lambda lines: b'\n'.join(lines) + b'\n'
    mutate_result = lambda tail: pack(rows[:-1] + [tail])
    lost_idx = next(i for i, row in enumerate(rows) if row.startswith(b'PASS  '))
    missing_one = pack(rows[:lost_idx] + rows[lost_idx+1:-1] + [result(p-1, 0)])
    print('removed archive row:', rows[lost_idx].decode())
    minimum = pack([rows[0], rows[1], b'-- Main menu launch rules', CAM, result(1, 0)])
    (Q / 'minimum-incomplete.txt').write_bytes(minimum)
    old_as_fail = pack(rows[:lost_idx] + [b'FAIL' + rows[lost_idx][4:]] + rows[lost_idx+1:])
    failed_rows = fail.splitlines()
    assert failed_rows[-2] == CAM
    suppressed = [row for row in failed_rows[:-1] if not row.startswith(b'FAIL  ')]
    assert len(failed_rows) - len(suppressed) == 2
    print('removed historical failure:', next(row for row in failed_rows if row.startswith(b'FAIL  ')).decode())
    hidden = pack(suppressed + [result(sum(row.startswith(b'PASS  ') for row in suppressed), 0)])
    (Q / 'failure-row-removed.txt').write_bytes(hidden)
    fr = filt.splitlines()
    assert fr[0].startswith(b'PASS  Requested test filter matches a step')
    # Deliberately repair filtered framing and add full marker to isolate only the filter guard.
    filt_with_marker = pack(fr[1:3] + [fr[0], b'-- Main menu launch rules'] + fr[3:])
    checks = {
        'archive-pass': (good, 0), 'archive-fail': (fail, 1), 'archive-filtered-as-full': (filt, 1),
        'absent': (None, 1), 'empty': (b'', 1), 'directory': (DIR, 1), 'permission-denied': (DENIED, 1),
        'malformed': (mutate_result(b'RESULT bogus'), 1), 'duplicate': (pack(rows + [rows[-1]]), 1),
        'negative': (mutate_result(result(-1, 0)), 1), 'inconsistent-total': (mutate_result(result(p+1, 0)), 1),
        'trailing': (pack(rows + [b'INFO  trailing']), 1), 'concealed-by-total': (old_as_fail, 1),
        'filter-with-marker': (filt_with_marker, 1), 'truncated-mid': (pack(rows[:len(rows)//2]), 1),
        'truncated-newline': (pack(rows)[:-1], 1), 'forged-no-camera': (pack(rows[:-2] + [result(p-1, 0)]), 1),
        'camera-not-last': (pack(rows[:-1] + [b'INFO  late', rows[-1]]), 1),
        'duplicate-camera': (pack(rows[:-1] + [CAM, result(p+1, 0)]), 1),
        'no-suite-marker': (pack([r for r in rows if r != b'-- Main menu launch rules']), 1),
        'CRLF': (b'\r\n'.join(rows) + b'\r\n', 0), 'UTF16LE': (b'\xff\xfe' + pack(rows).decode('ascii').encode('utf-16-le'), 0),
        'mixed-endings': (pack(rows).replace(b'\n', b'\r\n', 1), 1),
        'one-check-removed-retotalled': (missing_one, 1), 'minimum-incomplete': (minimum, 1),
        'historical-failure-removed-retotalled': (hidden, 1),
    }
    path = work / 'direct.txt'
    diffs = []
    for name, (data, expected) in checks.items():
        put(path, data)
        code, why = validate(path)
        print('validator', name, 'expected', expected, 'observed', code, why)
        if code != expected:
            diffs.append(name)
        if path.is_dir():
            path.rmdir()
        else:
            path.unlink(missing_ok=True)
    cases = [dict(emitted=fail), dict(emitted=good), {}, dict(emitted=filt), dict(editor=17, emitted=good), dict(build=5)]
    fix = [1, 0, 1, 1, 17, 5]
    for root in (r'C:\QA', r'C:\QA Space (x86) & Fixtures'):
        for w, case, expected in zip(witness, cases, fix, strict=True):
            got = model(base.decode(), root, work, **case)
            assert (got[0], got[2]) == (w['exit'], w['log']), got
            print('base model', root, w['case'], got)
            got = model(head.decode(), root, work, **case)
            print('head model', root, w['case'], got)
            assert got[0] == expected
            assert got[1] == (['build'] if case.get('build') else ['build', 'editor'] if case.get('editor') else ['build', 'editor', 'validator'])
        for name, case, expected in [
            ('stale-deletion-fails', dict(old=good, lock=True), 1),
            ('stale-deleted-no-editor-output', dict(old=good), 1),
            ('old-pass-current-fail', dict(old=good, emitted=fail), 1),
            ('old-fail-current-pass', dict(old=fail, emitted=good), 0),
            ('old-report-reappears-during-build-editor-writes-nothing', dict(built=good), 1),
            ('reappeared-old-report-overwritten-by-editor-fail', dict(built=good, emitted=fail), 1),
            ('new-minimum-incomplete', dict(emitted=minimum), 1),
            ('no-python', dict(python=False, emitted=good), 1),
            ('negative-editor-code', dict(editor=-1073741819, emitted=good), -1073741819),
        ]:
            got = model(head.decode(), root, work, **case)
            print('head model', root, name, 'expected', expected, 'observed', got)
            if name == 'stale-deletion-fails':
                assert got[1] == []
            if name.startswith('old-report-reappears'):
                assert int((work / 'SelfTest.txt').stat().st_mtime) == 946684800
            if got[0] != expected:
                diffs.append(name)
    # Roll back one guard at a time on private copies/in memory; no tracked edits.
    for guard, case, expected in [
        ('if exist "%REPORT%" goto :stale', dict(old=good, lock=True), 0),
        ('if not "%CODE%"=="0" goto :done', dict(build=5, emitted=good), 0),
        ('if not "%CODE%"=="0" goto :done', dict(editor=17, emitted=good), 0),
        ('if not exist "%PY%" goto :nopython', dict(python=False, emitted=good), 1),
    ]:
        lines = head.decode().splitlines()
        at = [i for i, line in enumerate(lines) if line == guard]
        del lines[at[-1] if case.get('editor') else at[0]]
        got = model('\n'.join(lines), root, work, **case)
        prior = model(head.decode(), root, work, **case)
        print('wrapper guard removed', guard, 'case keys', sorted(case), 'before', prior, 'after', got)
        assert got[0] == expected and prior != got
    for guard, case, remove in [
        ('reconcile', 'inconsistent-total', '    if pass_rows != passed or fail_rows != failed:'),
        ('zero-failed', 'archive-fail', '    if failed != 0:'),
        ('full-marker', 'no-suite-marker', '    if FULL_SUITE_SECTION not in sections:'),
        ('filter-check', 'filter-with-marker', '    if any(ln.startswith("PASS  " + FILTER_CHECK) for ln in body):'),
        ('unique-camera', 'duplicate-camera', '    if len(camera) != 1:'),
        ('final-camera', 'camera-not-last', '    if body[-1] != CAMERA_PASS:'),
    ]:
        code = REPORT.read_text().splitlines(keepends=True)
        i = code.index(remove + '\n')
        end = i + 1
        while code[end].startswith('        '):
            end += 1
        del code[i:end]
        altered = work / 'mutant.py'
        altered.write_text(''.join(code))
        put(path, checks[case][0])
        got = validate(path, altered)
        print('validator guard removed', guard, case, got)
        assert got[0] == 0
        path.unlink()
    print('CONTRADICTIONS', diffs)
    assert set(diffs) == {'minimum-incomplete', 'one-check-removed-retotalled', 'historical-failure-removed-retotalled', 'old-report-reappears-during-build-editor-writes-nothing', 'new-minimum-incomplete'}, diffs
    return 1  # QA return: contract contradictions, not a harness failure

with tempfile.TemporaryDirectory(prefix='QA with spaces (x86) & ', dir=Q) as temp:
    sys.exit(main(Path(temp)))
