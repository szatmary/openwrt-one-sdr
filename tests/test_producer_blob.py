#!/usr/bin/env python3
"""apply-producer.py carries window_dma.S pre-assembled, for users without a
toolchain. Those bytes must be what the source assembles to."""
from pathlib import Path
import runpy, sys, tempfile, unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'firmware/streaming'), str(ROOT/'tools')]
from assemble import assemble, missing_tools


class Blob(unittest.TestCase):
    @unittest.skipIf(missing_tools(), f'needs tools/{", tools/".join(missing_tools())}')
    def test_embedded_producer_matches_the_source(self):
        embedded = runpy.run_path(str(ROOT/'firmware/streaming/apply-producer.py'))['CODE']
        with tempfile.TemporaryDirectory() as tmp:
            built = assemble(Path(tmp))
        self.assertEqual(built.hex(), embedded.hex(),
                         f'source assembles to {len(built)} bytes, embedded copy has {len(embedded)}')


if __name__ == '__main__':
    unittest.main()
