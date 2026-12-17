#!/bin/sh
set -eu
cd "$(dirname "$0")"
pin_jade=6e334caaed9d0fa5177aed60881fbdacde7a9081
pin_ref=2c0c8fded43a42bea6d64300a1cc95f6a6f805b4
checkout() {
    repo="$1" dir="$2" pin="$3"
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
        git -C "$dir" fetch --depth=1 "$repo" "$pin"
        git -C "$dir" checkout --detach FETCH_HEAD
    fi
    test "$(git -C "$dir" rev-parse HEAD)" = "$pin"
    git -C "$dir" diff --quiet HEAD -- .
}
checkout https://github.com/DmitriiKJ/Jade.git jade "$pin_jade"
checkout https://github.com/SHRINCS/shrincs-bip.git pr59 "$pin_ref"
while read -r hash file ignored; do
    case "$hash" in jade|pr59) continue ;; esac
    [ "$(git hash-object "$file")" = "$hash" ]
done < SOURCE-PINS.txt
python3 -B prepare.py
lib=jade/main/shrincs_bip
cc -D_POSIX_C_SOURCE=200809L -std=c11 -O3 -fno-strict-aliasing -Wall -Wextra \
   -Ihost -Ibuild -I"$lib" -Wl,--wrap=shr_fxmss_sign -fPIC -shared \
   host/test.c "$lib"/shr_bds.c "$lib"/shr_fors.c "$lib"/shr_hash.c \
   "$lib"/shr_pool.c "$lib"/shr_wots.c "$lib"/shr_xmss.c "$lib"/shrincs_bip.c \
   jade/main/slh_dsa/sha2_256.c jade/main/pq_hw_sha.c -o build/timed.so
python3 -B check_pair.py
