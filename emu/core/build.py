"""Builds the emulator with the C compiler from the Python package "ziglang" (no other compiler needed):
  dump/sim/core.exe  for investigating (hooks on every instruction: -t, -say, -cov, -calls ...)
  dump/sim/fast.exe  for the live window (same behaviour, no hooks)
  dump/sim/ebl.exe   runs LG's flashing program
The names end in .exe on Linux and macOS too."""
import os,platform,subprocess,sys
os.chdir(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))); os.makedirs('dump/sim',exist_ok=True)
C='emu/core/'; arm=platform.machine().lower() in ('arm64','aarch64'); ALL={'core':['main',1],'fast':['main',0],'ebl':['ebl',1]}
T=os.environ.get('ZIG_TARGET') or ('aarch64' if arm else 'x86_64')+('-windows-gnu' if os.name=='nt' else '-macos' if sys.platform=='darwin' else '-linux-gnu')
ps=[(n,subprocess.Popen([sys.executable,'-m','ziglang','cc','-O3','-fno-strict-aliasing','-w','-target',T,*(['-DTRACE'] if ALL[n][1] else []),C+ALL[n][0]+'.c',C+'soc.c',C+'cpu.c',*([] if 'windows' in T else ['-lpthread','-lm']),'-o','dump/sim/'+n+'.exe'])) for n in (sys.argv[1:] or ALL)]
bad=[n for n,p in ps if p.wait()]
if bad: sys.exit('could not build '+', '.join(bad))
