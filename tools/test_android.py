#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run NDK-built integration executables on an explicitly selected Android device."""
import argparse
import json
import shlex
import subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--serial',required=True);p.add_argument('--adb-host',default='127.0.0.1');p.add_argument('--binaries',type=Path,required=True);a=p.parse_args()
adb=['adb','-H',a.adb_host,'-P','5037','-s',a.serial]
def run(args):
 r=subprocess.run(adb+list(map(str,args)),text=True,capture_output=True,timeout=180)
 if r.returncode:raise RuntimeError(r.stdout+r.stderr)
 return r.stdout
remote='/data/local/tmp/nonpareil-native-tests'
run(['shell','mkdir','-p',remote])
for name in ['np-model-test','np-peripheral-test','np-extended-test','np-module-test','np-program-test','np-extended15-test','np-memory-module-test','np-audio-test','np-hpil-test','np-hpil-tcp-test','np-state-test','np-infrared-test','np-lod-test','np-module-placement-test','np-timer-test','np-debugger-test','np-mnemonics-test','np-hp65-test','np-hp65-card-test','np-trace-test','np-breakpoint-test','np-memory-edit-test','np-module-info-test','np-dump-test','np-thermal-udp-test','np-ncd-errors-test','np-kml-commands-test','np-module-persistence-test','np-rambox-test','np-hepax-rambox-test','np-hp25c-test','np-pick-state-test']:
 run(['push',a.binaries/name,remote+'/'+name]);run(['shell','chmod','755',remote+'/'+name])
run(['push',ROOT/'build/all-calculators',remote+'/'])
run(['push',ROOT/'ncd/41c/82143a.mod',remote+'/printer.mod'])
run(['push',ROOT/'roms/41-modules/HPIL.MOD',remote+'/hpil.mod'])
run(['push',ROOT/'roms/41-modules/IR-PRINT.MOD',remote+'/infrared.mod'])
models=json.loads((ROOT/'build/all-calculators/models.json').read_text())['models']
results=[]
for m in models:
 path=f"all-calculators/{m['id']}/{m['id']}.kml"
 output=run(['shell',f'cd {remote} && ./np-model-test {shlex.quote(path)}'])
 if 'illegal opcode' in output:raise RuntimeError(output)
 run(['shell',f'cd {remote} && ./np-debugger-test {shlex.quote(path)}'])
 print('PASS Android',m['id']);results.append({'model':m['id'],'output':output.strip()})
run(['shell',f'cd {remote} && ./np-hp65-test all-calculators/65/65.kml'])
for model in ['65','11c']:
 run(['shell',f'cd {remote} && ./np-hp65-card-test all-calculators/{model}/{model}.kml'])
for model in ['35','35-early','25','55','65','67','15c','16c','41cv']:
 run(['shell',f'cd {remote} && ./np-mnemonics-test all-calculators/{model}/{model}.kml'])
for model in ['67','97','19c','91','92']:
 run(['shell',f'cd {remote} && ./np-peripheral-test all-calculators/{model}/{model}.kml'])
run(['shell',f'cd {remote} && ./np-extended-test all-calculators/16c-extended/16c-extended.kml'])
run(['shell',f'cd {remote} && ./np-module-test all-calculators/41cv/41cv.kml {remote}/printer.mod'])
run(['shell',f'cd {remote} && ./np-program-test all-calculators/41cv/41cv.kml'])
run(['shell',f'cd {remote} && ./np-extended15-test all-calculators/15c-192/15c-192.kml'])
run(['shell',f'cd {remote} && ./np-memory-module-test all-calculators/41c/41c.kml'])
run(['shell',f'cd {remote} && ./np-audio-test all-calculators/41cv/41cv.kml'])
for name in ['np-hpil-test','np-hpil-tcp-test']:
 run(['shell',f'cd {remote} && ./{name} all-calculators/41cv/41cv.kml {remote}/hpil.mod'])
run(['shell',f'cd {remote} && ./np-state-test all-calculators/41cv/41cv.kml'])
run(['shell',f'cd {remote} && ./np-infrared-test all-calculators/41cv/41cv.kml {remote}/infrared.mod'])
run(['shell',f'cd {remote} && ./np-module-placement-test all-calculators/41cv/41cv.kml'])
run(['shell',f'cd {remote} && ./np-timer-test all-calculators/41cx/41cx.kml'])
for model in ['41c','41cv','41cx']:
 run(['shell',f'cd {remote} && ./np-lod-test all-calculators/{model}/{model}.kml'])
for model in ['35','25','67','41cv','41cx']:
 run(['shell',f'cd {remote} && ./np-breakpoint-test all-calculators/{model}/{model}.kml'])
for model in ['35','25','15c','41cv']:
 run(['shell',f'cd {remote} && ./np-trace-test all-calculators/{model}/{model}.kml'])
for model in ['41cx','15c']:
 run(['shell',f'cd {remote} && ./np-memory-edit-test all-calculators/{model}/{model}.kml'])
run(['shell',f'cd {remote} && ./np-module-info-test all-calculators/41cv/41cv.kml {remote}/hpil.mod'])
for model in ['41c','41cv','41cx','15c']:
 run(['shell',f'cd {remote} && ./np-dump-test all-calculators/{model}/{model}.kml'])
run(['shell',f'cd {remote} && ./np-thermal-udp-test all-calculators/41cv/41cv.kml {remote}/printer.mod'])
for name in ['np-ncd-errors-test','np-kml-commands-test']:
 run(['shell',f'cd {remote} && ./{name} all-calculators/15c/15c.kml'])
run(['shell',f'cd {remote} && ./np-module-persistence-test all-calculators/41cv/41cv.kml'])
for model in ['41c','41cv','41cx']:
 for test in ['np-rambox-test','np-hepax-rambox-test']:
  run(['shell',f'cd {remote} && ./{test} all-calculators/{model}/{model}.kml'])
for model in ['25','25c']:
 run(['shell',f'cd {remote} && ./np-hp25c-test all-calculators/{model}/{model}.kml'])
for model in ['19c','91','92','97']:
 run(['shell',f'cd {remote} && ./np-pick-state-test all-calculators/{model}/{model}.kml'])
(ROOT/'build/android-test-results.json').write_text(json.dumps(results,indent=2)+'\n')
print('PASS Android cards, printer, extended memory, modules, RAW/DM41, tones, HP-IL TCP checked state restore infrared UDP and V41 LOD')
