"""Đo coverage mã C bằng GCC/gcov; không tính mã Python và không loại nhánh lỗi."""
import argparse
import gzip
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import hashlib
from datetime import datetime,timedelta,timezone

root=Path(__file__).resolve().parents[1]
build=root/'build/coverage'
reports=root/'reports'
parser=argparse.ArgumentParser()
parser.add_argument('--minimum',type=float,default=90.0)
parser.add_argument('--baseline',action='store_true')
parser.add_argument('--unit-only',action='store_true')
args=parser.parse_args()
build.mkdir(parents=True,exist_ok=True);reports.mkdir(exist_ok=True)
# Chỉ dọn dữ liệu gcov đã sinh, không xóa mã nguồn hoặc dữ liệu ứng dụng.
for pattern in ['*.gcda','*.gcno','*.gcov.json.gz']:
    for p in build.glob(pattern):p.unlink()
flags=['gcc','-std=c11','-D_POSIX_C_SOURCE=200809L','-I'+str(root/'include'),
       '-Wall','-Wextra','-Wpedantic','-Werror','-g','-O0','--coverage']
sources={name: root/(name+'.c') for name in ['server','client']}
for name,source in sources.items():
    subprocess.run(flags+[str(source),'-o',str(build/name)],check=True)
if not args.baseline:
    for name in ['unit_server','unit_client']:
        wrappers=['connect','select','getsockopt','fcntl','socket','sigaction','read','recv','send','shutdown'] if name=='unit_client' else []
        wrappers+=['send','select','accept','bind','clock_gettime'] if name=='unit_server' else []
        role='server' if name=='unit_server' else 'client'
        subprocess.run(flags+['-D'+role.upper()+'_SOURCE="'+str(sources[role])+'"',str(root/f'tests/{name}.c')]+
                       ['-Wl,--wrap='+x for x in wrappers]+['-o',str(build/name)],check=True)
        run=subprocess.run([str(build/name)],cwd=build,text=True,capture_output=True,timeout=30)
        if run.returncode:print(run.stdout,run.stderr);raise SystemExit(run.returncode)

# Các test hệ thống dùng chính binary có instrument, trong workspace tạm.
with __import__('tempfile').TemporaryDirectory() as temporary:
    workspace=Path(temporary);(workspace/'build').mkdir()
    shutil.copytree(root/'tests',workspace/'tests',ignore=shutil.ignore_patterns('__pycache__'))
    shutil.copy2(build/'server',workspace/'server');shutil.copy2(build/'client',workspace/'client')
    if not args.unit_only:
        run=subprocess.run([sys.executable,'-m','unittest','discover','-s','tests','-p','test_*.py','-v'],
                           cwd=workspace,text=True,capture_output=True,timeout=120)
        (reports/'integration-test.log').write_text(run.stdout+run.stderr,encoding='utf-8')
        if run.returncode:print(run.stdout,run.stderr);raise SystemExit(run.returncode)

lines={};functions={};branches={};unit_lines={};unit_branches={};unit_functions={}
for note in sorted(build.glob('*.gcno')):
    run=subprocess.run(['gcov','--json-format','--branch-probabilities','--branch-counts',str(note)],
                       cwd=build,check=True,text=True,capture_output=True)
for path in build.glob('*.gcov.json.gz'):
    with gzip.open(path,'rt') as stream:data=json.load(stream)
    is_unit=path.name.startswith('unit_')
    for file in data['files']:
        source=Path(file['file']).resolve()
        if source not in sources.values():continue
        relative=next(name+'.c' for name,path in sources.items() if path==source)
        for row in file['lines']:
            key=(relative,row['line_number'])
            lines[key]=lines.get(key,0)+row['count']
            unit_lines.setdefault(key,0)
            if is_unit:unit_lines[key]+=row['count']
            for i,branch in enumerate(row.get('branches',[])):
                k=(*key,i);branches[k]=branches.get(k,0)+branch['count']
                unit_branches.setdefault(k,0)
                if is_unit:unit_branches[k]+=branch['count']
        for f in file.get('functions',[]):
            # main được đổi tên khi include vào unit test: cùng vị trí nguồn vẫn là một hàm.
            k=(relative,f['start_line']);functions[k]=functions.get(k,0)+f['execution_count']
            unit_functions.setdefault(k,0)
            if is_unit:unit_functions[k]+=f['execution_count']
summary={}
for source in sorted({name for name,_ in lines}):
    source_lines=[count for (name,_),count in lines.items() if name==source]
    summary[source]={'covered':sum(x>0 for x in source_lines),'total':len(source_lines),
                     'unit_covered':sum(count>0 for (name,_),count in unit_lines.items() if name==source)}
def metric(values):
    values=list(values);covered=sum(x>0 for x in values)
    return {'covered':covered,'total':len(values),'percent':round(100*covered/len(values),2) if values else 100}
result={'metric':'GCC gcov executable C lines; final standalone server.c/client.c, no source exclusions',
        'timestamp':datetime.now(timezone(timedelta(hours=7))).isoformat(),
        'mode':'unit-only' if args.unit_only else 'unit+integration',
        'compiler':subprocess.check_output(['gcc','--version'],text=True).splitlines()[0],
        'sources':{name:{'path':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest()} for name,path in sources.items()},
        'line':metric(lines.values()),'function':metric(functions.values()),'branch':metric(branches.values()),
        'unit_line':metric(unit_lines.values()),'unit_function':metric(unit_functions.values()),
        'unit_branch':metric(unit_branches.values()),
        'files':summary,'minimum_line_percent':args.minimum}
rows=['# Coverage mã C','',f"Thời điểm: {result['timestamp']}",'',
      f"Unit test riêng: **{result['unit_line']['percent']}%** ({result['unit_line']['covered']}/{result['unit_line']['total']} dòng).",
      f"Tất cả test: **{result['line']['percent']}%**; branch coverage: {result['branch']['percent']}%.",'',
      'Ngưỡng >90% áp dụng cho line coverage toàn bộ mã C, không phải branch coverage. Không loại dòng lỗi hoặc main().','',
      '| File | Unit covered | Tất cả test covered | Tổng dòng thực thi |','|---|---:|---:|---:|']
for name,info in summary.items():rows.append(f"| {name} | {info['unit_covered']} | {info['covered']} | {info['total']} |")
rows += ['', '### Mã SHA-256 của mã nguồn', '']
for name, source in result['sources'].items():
    rows.append(f"- {name}.c: `{source['sha256']}`")
(reports/'COVERAGE.md').write_text('\n'.join(rows)+'\n',encoding='utf-8')
print(json.dumps(result,indent=2))
if result['line']['percent']<=args.minimum:raise SystemExit('Coverage must be strictly greater than the required minimum.')
if not args.baseline and result['unit_line']['percent']<=args.minimum:
    raise SystemExit('Unit tests alone must exceed the required line coverage minimum.')

