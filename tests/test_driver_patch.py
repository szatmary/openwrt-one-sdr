#!/usr/bin/env python3
"""complete-local.patch is what gets built. Every file it creates that also
exists beside it (the readable, testable copy) must be identical."""
from pathlib import Path
import re, sys
here = Path(__file__).resolve().parents[1] / 'kernel/mt7915-icap'
patch = (here / 'complete-local.patch').read_text()

created = {}
for name, count, body in re.findall(
        r'^--- /dev/null\n\+\+\+ b/mt7915/(\S+)\n@@ -0,0 \+1,(\d+) @@\n((?:\+.*\n)*)',
        patch, re.M):
    lines = body.splitlines(keepends=True)
    assert len(lines) == int(count), f'{name}: hunk says {count} lines, has {len(lines)}'
    created[name] = ''.join(line[1:] for line in lines)

copies = sorted(p for p in here.iterdir() if p.suffix in ('.inc', '.h'))
bad = [p.name for p in copies if created.get(p.name) != p.read_text()]
if bad:
    sys.exit(f'complete-local.patch differs from: {", ".join(bad)}')
print(f'driver patch matches {len(copies)} files')
