"""Positive conformance check using public deterministic fixtures."""
import tempfile
from common import Q, call, gen, lib, load, store_file

x = lib("timed")
total = 0
for depth in (31, 255):
    for fixture in (0, 1):
        key, _ = gen(x, depth, fixture)
        with tempfile.TemporaryDirectory() as workdir:
            variants = []
            for name in ("stock", "pr59", "ram16"):
                fn, _ = store_file(x, key, name, workdir)
                record, _ = load(x, key, name, fn)
                variants.append((record, Q(0)))
            for i in range(depth + 1):
                signatures = [call(x, key, record, i, counter)[0] for record, counter in variants]
                assert signatures[0] == signatures[1] == signatures[2], (depth, fixture, i)
                total += 1
print(f"{total} synthetic positions: stock, PR #59 and RAM checkpoint signatures agree")
