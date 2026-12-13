#!/bin/bash
cd ~/l2hc_re
gcc -O2 \
  -DCLEANROOM_FIX_96K_ALIGN=600 -DCLEANROOM_FIX_96K_QUANT=1 \
  -DCLEANROOM_FIX_96K_SELTABLE=1 -DCLEANROOM_FIX_96K_SFCALC=1 \
  -DCLEANROOM_FIX_96K_SIGCALC=1 -DCLEANROOM_FIX_96K_CHTABLE=1 \
  -DCLEANROOM_FIX_96K_TBLSELECT=1 -DCLEANROOM_FIX_96K_CTRL=1 \
  -DCLEANROOM_FIX_96K_TBLORDER=1 -DCLEANROOM_FIX_96K_INTERLEAVE=1 \
  -DCLEANROOM_FIX_96K_PACKTBL=1 -DCLEANROOM_FIX_96K_T4LIMIT=1 \
  -DCLEANROOM_FIX_96K_SCALESEARCH=1 -DCLEANROOM_FIX_96K_CTRL2=1 \
  -DCLEANROOM_FIX_96K_RESBITS=1 -DCLEANROOM_TRACE_BITS=1 \
  -I third_party/l2hc-native .cache/cleanroom-playback/trace_clean.c -o /tmp/trace_ok -lm 2>&1 | head -5
/tmp/trace_ok 2>&1 | grep '^CLEAN_TRACE:' | sed 's/CLEAN_TRACE://' > /tmp/tok.csv
echo "bits=$(python3 -c "print(sum(int(x.split('/')[1]) for x in open('/tmp/tok.csv').read().strip().split(',') if x))")"
