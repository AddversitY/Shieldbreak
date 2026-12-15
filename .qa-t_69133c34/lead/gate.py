# Read-only WSL view: desktop checks are reserved for QA. No Windows probes.
import datetime, os, sqlite3, sys, time, subprocess
assert os.environ['HERMES_KANBAN_BOARD']=='shieldbreak'
print(datetime.datetime.now().astimezone().isoformat(), 'nice', os.nice(0), 'CPU', os.sched_getaffinity(0))
assert len(os.sched_getaffinity(0))==1 and os.nice(0)==19
db=sqlite3.connect('file:'+os.environ['HERMES_KANBAN_DB']+'?mode=ro',uri=True,timeout=1)
db.execute('pragma query_only=1')
busy=[]
for tid,status,when,num,title in db.execute("select id,status,scheduled_until,current_run_id,title from tasks where status in ('ready','scheduled','running') or id in ('t_303d2fcc','t_e926892c','t_812d5d25','t_97bce31f')"):
    print(tid,status,datetime.datetime.fromtimestamp(when).astimezone() if when else None,num,title)
    if tid in ('t_812d5d25','t_97bce31f'):
        note=db.execute("select summary from task_runs where task_id=? and ended_at is not null order by id desc limit 1",(tid,)).fetchone()[0]
        print(note)
        if 'release' not in note.lower(): busy.append('check lease '+tid)
    if tid!='t_dc63ec5f' and (status in ('running','ready') or (status=='scheduled' and when and when-time.time()<180)): busy.append(tid)
db.close()
ps=subprocess.check_output(['ps','-eo','pid,ni,stat,pcpu,comm'],text=True)
for line in ps.splitlines()[1:]:
    cmd=line.split(None,4)[-1].lower()
    if cmd.startswith(('python','hermes')): print(line)
    if any(t in cmd for t in ('clang','g++','c++','cc1','gcc','cmake','ninja','make','unreal','blender','capture','preflight','shader','ubt','powershell','pwsh','build','xbuild','msbuild','dotnet','render')):
        print(line);busy.append(cmd)
print('conflicts',busy)
sys.exit(2 if busy else 0)
