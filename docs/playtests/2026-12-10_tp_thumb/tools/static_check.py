"""Focused static checks on the edited translation unit (no Unreal toolchain in WSL)."""
import sys, re

def strip(src):
    # drop comments, strings and char literals so delimiter counts are meaningful
    src = re.sub(r'//[^\n]*', '', src)
    src = re.sub(r'/\*.*?\*/', '', src, flags=re.S)
    src = re.sub(r'TEXT\("(?:[^"\\]|\\.)*"\)', 'TEXT()', src)
    src = re.sub(r'"(?:[^"\\]|\\.)*"', '""', src)
    src = re.sub(r"'(?:[^'\\]|\\.)'", "''", src)
    return src

ok = True
for path in sys.argv[1:]:
    raw = open(path, encoding='utf-8').read()
    s = strip(raw)
    bal = {p: s.count(p[0]) - s.count(p[1]) for p in ('{}', '()', '[]')}
    print(path, 'delimiter balance', bal, 'CR bytes', raw.count('\r'), 'tabs-indented', raw.count('\n\t'))
    ok &= all(v == 0 for v in bal.values())
    # every use of the new names is declared
    for name in ('CVarGripThumbBaseEscape', 'ThumbBaseEscapeMax', 'bThumbBase'):
        uses = [i + 1 for i, l in enumerate(raw.splitlines()) if name in l]
        print('  %-24s lines %s' % (name, uses))
    # SolveGripContact: one declaration with the default, one definition without, call arities
    decl = re.findall(r'int32 SolveGripContact\([^;{]*\)\s*[;{]', s)
    print('  SolveGripContact declarations/definitions:', len(decl), ['default' if '= 0.f' in d else 'no default' for d in decl])
    calls = re.findall(r'(?<!int32 )SolveGripContact\(([^;]*?)\);', s)
    for c in calls:
        depth, args = 0, 1
        for ch in c:
            if ch in '([{<': depth += 1
            elif ch in ')]}>': depth -= 1
            elif ch == ',' and depth == 0: args += 1
        print('   call with %d args: %s' % (args, ' '.join(c.split())[:110]))
print('RESULT', 'PASS' if ok else 'FAIL')
