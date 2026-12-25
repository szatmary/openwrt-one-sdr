#!/usr/bin/env python3
"""Every wire format the driver exporter knows must be accepted by the on-board
start script and control daemon, which each keep their own list."""
from pathlib import Path
import re, sys
root = Path(__file__).resolve().parents[1]
driver = (root / 'kernel/mt7915-icap/udp-export.inc').read_text()
formats = re.findall(r'\[IQ_FMT_\w+\]\s*=\s*\{\s*"(\w+)"', driver)
assert 'iqd1' in formats and len(formats) > 1, formats

start = (root / 'tools/live/iq-udp-start.sh').read_text()
accepted = re.search(r'case "\$fmt" in (\S+)\)', start).group(1).split('|')
daemon = (root / 'tools/live/iq-c2d.c').read_text()
beacon = re.search(r'formats=([\w,]+)', daemon).group(1).split(',')
checked = re.findall(r'strcmp\(fmt,"(\w+)"\)', daemon)

for where, names in (('iq-udp-start.sh', accepted), ('iq-c2d beacon', beacon),
                     ('iq-c2d START', checked)):
    if sorted(names) != sorted(formats):
        sys.exit(f'{where} lists {sorted(names)}, driver has {sorted(formats)}')
print(f'format lists agree: {", ".join(formats)}')
