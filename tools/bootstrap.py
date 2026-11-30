"""Fetch pinned public dependencies and generate the embedded plugin archive."""
from pathlib import Path
import subprocess,zipfile
r=Path(__file__).resolve().parents[1];v=r/'vendor/microlink';commit='1cb8d1c8a8408ad1b9a339b18bed3e970b71dafe'
if not v.exists():
 subprocess.run(['git','clone','https://github.com/CamM2325/microlink.git',str(v)],check=True)
 subprocess.run(['git','-C',str(v),'checkout','--detach',commit],check=True)
if subprocess.check_output(['git','-C',str(v),'rev-parse','HEAD'],text=True).strip()!=commit:raise SystemExit('Unexpected MicroLink version; refusing to patch.')
patch=r/'patches/microlink-memory.patch'
if subprocess.run(['git','-C',str(v),'apply','--reverse','--check',str(patch)],capture_output=True).returncode:
 subprocess.run(['git','-C',str(v),'apply','--check',str(patch)],check=True)
 subprocess.run(['git','-C',str(v),'apply',str(patch)],check=True)
(v/'components/microlink/src/ml_json_view.h').write_bytes((r/'patches/ml_json_view.h').read_bytes())
with zipfile.ZipFile(r/'firmware/main/openclaw.zip','w',zipfile.ZIP_DEFLATED) as z:
 for p in sorted((r/'openclaw').iterdir()):
  if p.is_file() and p.suffix in ('.js','.json','.py','.md'):
   info=zipfile.ZipInfo('ink-terminal/'+p.name,date_time=(2026,1,1,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED;z.writestr(info,p.read_bytes())
print('Pinned dependencies ready.')
