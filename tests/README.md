# tests

Host-side tests that run without the board.

| File | Checks |
| --- | --- |
| `test_vita49.py` | builds the VITA 49 emitter (`host/stream/iq-vita49.c`), sends a known IQ pattern as VRT over loopback, and verifies what a receiver decodes: the IF-Context fields (centre frequency, sample rate, data format) and a value-exact sample round-trip, for both Ci8 and Ci16, with a contiguous packet sequence. |
| `test_producer_blob.py` | `producer.bin` is what `window_dma.S` assembles to (needs the nds32 binutils in `tools/`; skipped without them), and `apply-producer.py` loads from the release bundle layout. |

| `test_iq_fragment_conversion.py` | runs the driver's own sample conversion (`vrt8`, `vrt10`, `vrt14`, `vrt16`, both native strides, every fragment split) and checks the packed output with the host parser. AArch64 only. |
| `test_vrt_packed.c` | the host parser recovers every sample of the packed 10 and 14-bit profiles. |
| `test_driver_patch.py` | the files `complete-local.patch` creates match their copies in `kernel/mt7915-icap/`. |
| `test_format_lists.py` | the start script and control daemon accept exactly the driver's formats. |

## Run

```sh
python3 tests/test_vita49.py        # prints PASS, exits 0 on success
# on a non-AArch64 host (needs qemu-user binfmt):
CC="aarch64-linux-gnu-gcc -static" python3 tests/test_iq_fragment_conversion.py
```

Needs a C compiler (for the emitter) and Python 3. More coverage — the bridge's
shared-memory round-trip and the 14-bit packing math — is open work.
