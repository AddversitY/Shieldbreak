"""WSL, scratch output only. No real Build/Unreal or deletion. See README.md."""
import hashlib, pathlib, subprocess, json, sys, re, os
P=pathlib.Path
D=P(__file__).resolve().parent
H=lambda raw:hashlib.sha256(raw).hexdigest()
# Do not run a checkout or an arbitrary script. Hard pin the pre-reviewed wrapper bytes.
base=subprocess.check_output(['git','-C',sys.argv[1],'show','ef01505be635e2c5560b57ca3993f0028d1475a6:Tools/SelfTest.bat'],timeout=6)
if H(base)!='bcf756f24bb28a5682853f142243df95ca74c3ed7c07164b364ea47a443e5aa6':raise ValueError('source')
lines=['']+base.decode('ascii').splitlines()
cmd='/mnt/c/Windows/System32/cmd.exe'
root=P.cwd()/'runs';root.mkdir(exist_ok=False)
for n,b,r,fixture in [('negative',0,0,'failed'),('positive',0,0,'passed'),('missing',0,0,None),('filtered',0,0,'filtered'),('editor_error',0,17,'passed'),('build_error',5,0,None)]:
    x=root/n; tools=x/'Tools'; logs=x/'Saved/Logs';tools.mkdir(parents=True);logs.mkdir(parents=True)
    p=tools/'inert.cmd'
    # Keep orig 1,4,7,10,12-14,16-19 intact. 5/6 removed. No real mkdir/del or launch line.
    code=[lines[i] for i in (1,4,7,10)]+[f'"%SystemRoot%\\System32\\cmd.exe" /d /q /c exit {b}']+lines[12:15]
    if fixture:
        data=(D/(fixture+'.txt')).read_bytes()
        (tools/'fixture.txt').write_bytes(data)
        code += [r'copy /b "%~dp0fixture.txt" "%~dp0..\Saved\Logs\SelfTest.txt" >nul']
    code += [f'"%SystemRoot%\\System32\\cmd.exe" /d /q /c exit {r}']+lines[16:]
    p.write_bytes(('\r\n'.join(code)+'\r\n').encode('ascii'))
    unc=subprocess.check_output(['wslpath','-w',str(p)],text=True,timeout=3).strip()
    if not re.fullmatch(r'[A-Za-z0-9\\._ -]+',unc): raise ValueError('unsafe test directory')
    args=[cmd,'/d','/q','/c','call',unc]
    proc=subprocess.run(args,cwd='/mnt/c/Windows/System32',capture_output=True,timeout=5)
    (x/'stdout.bin').write_bytes(proc.stdout);(x/'stderr.bin').write_bytes(proc.stderr)
    log=(logs/'SelfTestRun.log').read_text().splitlines()
    if f'BUILDCODE={b}' not in [s.strip() for s in log] or log[-1].strip()!='DONE' or bool(b)==any(s.startswith('RUNCODE=') for s in log):raise ValueError(('log',log))
    if not b and f'RUNCODE={r}' not in [s.strip() for s in log]:raise ValueError(log)
    report=logs/'SelfTest.txt'
    if bool(fixture)!=report.exists() or fixture and report.read_bytes()!=data:raise ValueError('fixture copy')
    verdict=dict(case=n,argv=args,exit=proc.returncode,log=log,expected_success=n=='positive',false_success=proc.returncode==0 and n!='positive')
    if fixture:
        rows=data.decode('utf-8-sig').splitlines()
        verdict.update(sha256=H(data),passed=sum(s.startswith('PASS  ') for s in rows),failed=sum(s.startswith('FAIL  ') for s in rows),result=rows[-1])
    print(json.dumps(verdict),flush=True)
