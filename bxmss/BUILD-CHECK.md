# Jade Plus BDS build check

17 December 2026. Both development firmware variants compiled, linked and produced an ESP32-S3 app image. No device was flashed or benchmarked.

| Build | BDS setup | App bytes | App SHA-256 |
| --- | --- | ---: | --- |
| Baseline | Batched leaves | 1,495,744 | `67d2766ab2eff2e07d6da5b86de1ba21f2fa7e33822ec2b8b2e4affcc1fd8464` |
| Candidate | Direct leaf streaming | 1,495,424 | `56a12b62c8e21ab0122d809fadf1e232bb7e2846455751170848dfc13c4fa47b` |

- Base: [Dmytrii’s Jade `6e334ca`](https://github.com/DmitriiKJ/Jade/commit/6e334caaed9d0fa5177aed60881fbdacde7a9081).
- Tested local commit `2b6ec47697e8ebca81dfff979d28fd25b24f7781`. The same checkout was used with the benchmark flag off and on. The generated SDK configs were byte-identical (SHA-256 `19f5e95fb642b9cd0e5c9a85e9370efbaf56a88fadf49b14155d9b2678014c04`). Confirmed the flag `SHR_BENCH_BDS_STREAM` on the candidate’s main compilation unit and absent on the baseline.
- Jade `jade_v2 --dev`, ESP32-S3, normal amalgamated build, hardware SHA enabled with the same 1,024-compression yield. ESP-IDF pinned to `67c1de1eebe095d554d281952fde63c16ee2dca0` as in Jade's Dockerfile. Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`).
- Rebuild from the candidate checkout with the SDK above: `./tools/switch_to.sh jade_v2 --dev --skip-reconfigure`, then `IDF_TARGET=esp32s3 idf.py -B build-baseline -D SDKCONFIG=sdkconfig.baseline -D CMAKE_C_FLAGS= build` and `IDF_TARGET=esp32s3 idf.py -B build-stream -D SDKCONFIG=sdkconfig.stream -D CMAKE_C_FLAGS=-DSHR_BENCH_BDS_STREAM build`. Use the same configuration and pinned dependencies.
- Prior desktop check: 3,144 authentication paths and initial BDS states matched byte for byte. Traced temporary BDS setup allocation at depths 9 and 10 was 8,192 bytes versus zero; device heap, stack and timing have not been measured.

The change only tests BXMSS BDS setup. Compare single-worker with single-worker, since direct streaming bypasses the parallel batcher. UXMSS checkpoints, packed digest selection and stateless signing changes are outside this build check. The build hashes identify this run, not a claim that independent builds including app metadata will be bit-identical.
