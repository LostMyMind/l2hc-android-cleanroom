#!/usr/bin/env python3
"""Split l2hc_native.c into 6 layered .inc fragments, byte-for-byte preserving
the original source order. The new l2hc_native.c keeps the header #include
block (L1-44) then #includes each fragment in exact original order.

PHYSICAL split only: no code is edited or reordered. All cut points are at
preprocessor depth 0 and outside comments (verified). The compiler sees an
identical translation unit: same static visibility, same macro context, same
include resolution (fragments live in src/, so relative includes still work).
"""
import os

SRC = 'l2hc-native/src/l2hc_native.c'
HEADER_END = 44  # L1-44 stay in main file (all #include directives)
LAYOUT = [
    ('l2hc_layer0_config.inc',     45,  770),  # macros / constant tables / state struct
    ('l2hc_layer1_bitwriter.inc', 771, 1026),  # bitwriter + MDCT/cos DSP primitives
    ('l2hc_layer2_api.inc',       1027, 1128),  # GetSize/Init/SetParam
    ('l2hc_layer3_psy_quant.inc', 1129, 2500),  # band table/SF/psy/quant/joint search
    ('l2hc_layer4_pack.inc',      2501, 3536),  # optimize + pack_mdct_res + pack_frame
    ('l2hc_layer5_apply.inc',     3537, 3823),  # EncApply + native wrapper API
]

def main():
    lines = open(SRC, encoding='utf-8', errors='replace').read().split('\n')
    src_dir = os.path.dirname(SRC)
    total = 0
    for name, a, b in LAYOUT:
        chunk = lines[a-1:b]
        path = os.path.join(src_dir, name)
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(chunk) + '\n')
        total += b - a + 1
        print(f"{name}: L{a}-{b} ({b-a+1} lines)")
    # build new main file: original header + include directives
    header = lines[:HEADER_END]
    banner = [
        '',
        '/* --- Architecture refactor (dev): layered physical split. ---',
        ' * Fragments are #included in original order; this translation unit is',
        ' * byte-equivalent to the pre-split single file. See tools/refactor/.',
        ' */',
    ]
    includes = ['#include "' + name + '"' for name, _, _ in LAYOUT]
    new_main = header + banner + includes
    with open(SRC, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(new_main) + '\n')
    print(f"main file: L1-{HEADER_END} + {len(includes)} includes = {len(new_main)} lines")
    print("fragment lines total:", total)

if __name__ == '__main__':
    main()
