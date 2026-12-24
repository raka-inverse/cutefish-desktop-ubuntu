from pathlib import Path
import subprocess as sp,tarfile,re,sys,tempfile
def run(*args):
 return sp.check_output(args,text=True)
owners={}
for f in Path('/var/lib/dpkg/info').glob('*.list'):
 for path in f.read_text(errors='replace').splitlines(): owners[path]=f.name.split(':')[0].split('.')[0]
seen={}
pkgs=set()
bad=[]
for f in sorted(Path('packages').rglob('*.deb')):
 name=run('dpkg-deb','-f',f,'Package').strip()
 print(run('dpkg-deb','-I',f))
 if f.parent==Path('packages'): pkgs.add(name)
 with tempfile.TemporaryDirectory() as tmp:
  sp.check_call(['dpkg-deb','-e',f,tmp])
  for script in ('preinst','postinst','prerm','postrm','triggers'):
   p=Path(tmp)/script
   if p.exists(): print(name,script,p.read_text())
 proc=sp.Popen(['dpkg-deb','--fsys-tarfile',f],stdout=sp.PIPE)
 with tarfile.open(fileobj=proc.stdout,mode='r|') as t:
  for ent in t:
   path='/'+ent.name.removeprefix('./')
   if ent.uid or ent.gid: bad.append(('ownership',name,path))
   if ent.isdir(): continue
   if path in seen or (path in owners and owners[path]!=name): bad.append(('conflict',name,path,seen.get(path,owners.get(path))))
   seen[path]=name
 if proc.wait(): sys.exit(1)
meta=list(Path('packages').glob('cutefish-desktop-ubuntu_*.deb'))

if len(meta)!=1:
 print('ERROR: Expected exactly one Ubuntu metapackage')
 sys.exit(1)

depends=run('dpkg-deb','-f',meta[0],'Depends')

required=set()

for dep in depends.split(','):
 name=dep.strip().split()[0]
 if name.startswith('cutefish-') or name=='xdg-desktop-portal-cutefish':
  required.add(name)

missing=required-pkgs

print('=== Ubuntu Full Desktop Audit ===')
print('Generated packages:',len(pkgs))
print('Required local packages:',len(required))
print('Missing packages:',sorted(missing))
print('File conflicts and ownership issues:',bad)

session='/usr/share/wayland-sessions/cutefish-wayland.desktop'

if session not in seen:
 print('ERROR: Cutefish Wayland session missing')
 sys.exit(1)

if bad or missing:
 sys.exit(1)

print('Ubuntu Full Desktop package audit passed')
