# SHRINCS optimisations for the Jade Plus benchmark

Two independent experiments. Both use public synthetic inputs, retain the signature format and are not production signing code.

| Experiment | What changes | What we verified |
| --- | --- | --- |
| [BXMSS BDS streaming](bxmss/bds-stream.patch) | Generate each leaf directly into the BDS stack instead of allocating a batch. | Temporary desktop setup allocation fell from 8,192 B to 0 B at depths 9 and 10. Initial state and 3,144 authentication paths matched. Both full Jade Plus development firmware variants built. |
| [UXMSS volatile checkpoints](uxmss/host/test.c) | Retain public intermediate nodes in RAM across a batch, saving repeated sibling reconstruction. | The earlier Linux Jade-code replay found that 15 checkpoints at depth 255 added 240 B of public-node RAM, while sibling parent hashes over a full lifetime fell from 32,385 to 1,905. Rebuilding for individual requests could lose the benefit. The supplied check compares signature bytes at depths 31 and 255. |

## Build and reproduce

- **BXMSS firmware:** use the [tested Jade branch](https://github.com/bruce-104/Jade/tree/bench/jade-plus-bds-stream) and [build record](bxmss/BUILD-CHECK.md). The patch in this repo is the same functional change against Jade commit 6e334caaed9d0fa5177aed60881fbdacde7a9081. This is a single-worker comparison because streaming bypasses the batching pool.
- **UXMSS host comparison:** on Linux with Git, Python 3 and GCC/GNU ld, run `sh uxmss/build.sh`. It fetches only the exact upstream revisions in SOURCE-PINS.txt, verifies the required blobs and builds the existing host harness. The checkpoint path is in host/test.c. It is not wired into Jade firmware and does not change persistence or counter handling. The check verifies equivalence, not timings.

For a first on-device comparison, measure BXMSS setup time and peak internal RAM on the same Jade Plus development unit, using the same single-worker setup, seed fixture, inputs and SHA configuration. No measurements on a physical unit are claimed here.

Jade and the underlying reference implementations retain their upstream licences and attribution. The Jade files are obtained from the pinned public upstream; the SHRINCS reference used in the test is PR #59 at 2c0c8fded43a42bea6d64300a1cc95f6a6f805b4.
