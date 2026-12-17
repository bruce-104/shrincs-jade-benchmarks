"""Generate host-only translation units. Never edit the firmware checkout."""
from pathlib import Path
import hashlib
src=Path('jade/main/shrincs_bip/shr_fxmss.c').read_text()
out=Path('build')
out.mkdir(exist_ok=True)
# The unchanged function remains the stock control. Copy its exact validation,
# WOTS+C and dispatcher logic for the alternate path. No chain shortcuts.
fn=src[src.index('bool shr_fxmss_sign('):src.index('    const uint32_t own_slot =')]
fn=fn.replace('bool shr_fxmss_sign(', 'static bool alt_sign(')
fn+='''
    if (!leaf_cache || balanced || !test_path(base, tree_depth, leaf_depth, leaf_index, leaf_cache, auth))
        return false;
    if (cb) cb(prog_end,cb_ud);
    return true;
}
'''
# These counters are active only in the separate untimed build.
for name,tick in [('shr_fxmss_leaf','leaf_calls'),('shr_fxmss_parent','parent_calls')]:
    off=src.index('{',src.index('void '+name+'('))+1
    src=src[:off]+'\n#ifdef METER\n    ++'+tick+';\n#endif\n'+src[off:]
(out/'fx.inc').write_text(src+'\n'+fn)
# An independent build splits a valid-record load into read/tag and full root walk.
# No checks are bypassed. The clock is inside the load to separate the two intervals.
driver=Path('host/test.c').read_text()
where='if(!walk(p,pk,0,mode==STORED16))return 0;'
assert driver.count(where)==1
driver=driver.replace('int load_record(', 'static Measure phase;\nvoid read_phase(Measure *m){*m=phase;}\nint load_record(')
driver=driver.replace(where,'start(&phase);\n        '+where+'\n        stop(&phase);')
(out/'phase.c').write_text(driver)
