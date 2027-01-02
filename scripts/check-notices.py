"""Verify notice integrity, not license compatibility. Run at repo root."""
import hashlib
import sys
from pathlib import Path
src = Path('src')
projects = Path('scripts/projects').read_text().split()
pins = dict((n,r) for n,r,h in (s.split() for s in Path('versions.lock').read_text().splitlines()))
register = Path('UPSTREAM.md').read_text()
if set(pins) != set(projects) | {'packaging','skia'} or any(r not in register for r in pins.values()):
    sys.exit('Review changed source pins and UPSTREAM.md')
paths = list(map(Path,['LICENSE','NOTICE','UPSTREAM.md','src/packaging/README.md',
    'src/plymouth-theme/README.md','src/plymouth-theme/cutefish-logo/cutefish-logo.script',
    'src/wallpapers/avatars/README.md','src/icons/README.md']))
paths.extend(src.glob('*/LICENSE*'))
paths.extend(src.glob('packaging/debian/*/debian/copyright'))
for n in projects + ['cutefish-ghostty-vt']:
    p = src/'packaging/debian'/n/'debian/copyright'
    t = p.read_text()
    if not all(k in t for k in ('\nFiles:', '\nCopyright:', '\nLicense:')):
        sys.exit('Incomplete copyright: '+n)
for s in ('ghost','pins'):
    t = Path('scripts',s).read_text()
    if 'sources/packaging-' in t or 'src/packaging/debian/cutefish-ghostty-vt' not in t:
        sys.exit('Review local packaging path: '+s)
for n in ('zig','upstream'):
    paths.append(src/'packaging/debian/cutefish-ghostty-vt'/n)
expected = Path('notice-checksums.txt')
data = ''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+str(p)+'\n' for p in sorted(paths))
if sys.argv[1:] == ['--record']:
    expected.write_text(data)
elif data != expected.read_text():
    sys.exit('Notice inventory changed. Review before running --record.')
print('PASS:',len(paths),'tracked notices, metadata and pins. Legal review remains separate.')
