# SPDX-License-Identifier: MIT
"""Assemble window_dma.S into the raw bytes that go into the firmware.

Needs the nds32 binutils in tools/ (nds32-as, nds32-ld, nds32-objcopy and
ldscripts/); see docs/reproduce.md.
"""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ['nds32-as', 'nds32-ld', 'nds32-objcopy']
LOAD_VA = 0xe009b000


def missing_tools():
    return [name for name in [*TOOLS, 'ldscripts'] if not (ROOT/'tools'/name).exists()]


def assemble(out):
    """Build dma.o, dma.elf and dma.bin in `out`; return the code bytes."""
    def run(tool, *args):
        subprocess.run([str(ROOT/'tools'/('nds32-'+tool)), *map(str, args)], check=True)
    run('as', '-EL', '-o', out/'dma.o', ROOT/'firmware/streaming/window_dma.S')
    run('ld', '-L', ROOT/'tools/ldscripts', '--no-relax', f'-Ttext={LOAD_VA:#x}',
        '--defsym=command_resume=0xe006cf6c', '--defsym=command_null=0xe006cfa2',
        '--defsym=packet_alloc=0xe003d500', '--defsym=packet_free=0xe003d57a',
        '--defsym=reclaim=0x0081b5b2', '-e', 'command', '-o', out/'dma.elf', out/'dma.o')
    run('objcopy', '-O', 'binary', out/'dma.elf', out/'dma.bin')
    return (out/'dma.bin').read_bytes()
