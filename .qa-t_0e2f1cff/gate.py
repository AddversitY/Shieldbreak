import os,sqlite3,datetime
c=sqlite3.connect('file:'+os.environ['HERMES_KANBAN_DB']+'?mode=ro',uri=True)
print(datetime.datetime.now().astimezone().isoformat())
for row in c.execute("select id,status,title from tasks where status in ('running','scheduled','ready') or id in ('t_97bce31f','t_812d5d25','t_a61b2f02') order by status,title"):
    print(row)
for row in c.execute("select task_id,datetime(json_extract(payload,'$.scheduled_until'),'unixepoch','localtime'),substr(payload,1,220) from task_events where kind='scheduled' and task_id in ('t_97bce31f','t_812d5d25','t_f7e010f9') order by rowid desc limit 5"):
    print(row)
