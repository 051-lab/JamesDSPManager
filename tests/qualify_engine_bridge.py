#!/usr/bin/env python3
"""Strict native shared-engine bridge verification; output is never reused."""
import argparse,json,os,subprocess,shlex,hashlib
from collections import Counter
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def qualify(mode,output):
 output.mkdir(parents=True,exist_ok=False);report={'status':'running','mode':mode,'commands':[]}
 def run(argv):
  n=len(report['commands']);r=subprocess.run(list(map(str,argv)),capture_output=True,timeout=600,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1:abort_on_error=1','UBSAN_OPTIONS':'halt_on_error=1:print_stacktrace=1'})
  (output/f'command-{n}.stdout').write_bytes(r.stdout);(output/f'command-{n}.stderr').write_bytes(r.stderr);report['commands'].append(dict(argv=list(map(str,argv)),exit_code=r.returncode));
  if r.returncode:raise ValueError(f'command failed; inspect command-{n} logs')
  return r.stdout.decode()
 try:
  report['revision']=run(['git','-C',ROOT,'rev-parse','HEAD']).strip();report['source_status']=run(['git','-C',ROOT,'status','--porcelain']).strip();build=output/'build'
  run(['cmake','-S',ROOT/'tests/native','-B',build,'-DCMAKE_BUILD_TYPE='+mode,'-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'])
  run(['cmake','--build',build,'--parallel','4'])
  core=(ROOT/'Main/libjamesdsp/jni/jamesdsp/jdsp').resolve();expected={p.resolve() for p in core.rglob('*.c')}
  commands=json.loads((build/'compile_commands.json').read_text());ordinary=[];hooks=[]
  for command in commands:
   args=command.get('arguments') or shlex.split(command['command'])
   if not {'-fno-fast-math','-fno-finite-math-only'}.issubset(args):raise ValueError('strict nonfinite flags absent')
   source=(Path(command['directory'])/command['file']).resolve()
   if source in expected:(hooks if any(a.startswith('-DJDSP_TEST_HOOKS') for a in args) else ordinary).append(source)
  for sources in [ordinary,hooks]:
   if set(sources)!=expected or any(count!=1 for count in Counter(sources).values()):raise ValueError('ordinary/hook production inventory mismatch')
  symbols=run(['nm','--defined-only',build/'libjdsp_core_baseline.a'])
  if 'ForTests' in symbols:raise ValueError('test-only symbol in ordinary archive')
  report['production_sources']=sorted(str(p) for p in expected)
  report['archives']=[dict(path=str(build/name),sha256=hashlib.sha256((build/name).read_bytes()).hexdigest()) for name in ['libjdsp_core_baseline.a','libjdsp_core_test_hooks.a']]
  run(['ctest','--test-dir',build,'--output-on-failure'])
  report['status']='pass'
 except (OSError,ValueError,subprocess.TimeoutExpired) as e:report.update(status='fail',error=str(e))
 (output/'summary.json').write_text(json.dumps(report,indent=2)+'\n');return report
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--mode',choices=['Debug','Release'],required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();r=qualify(a.mode,a.output.resolve());print(r['status'],r.get('error',''));raise SystemExit(r['status']!='pass')
