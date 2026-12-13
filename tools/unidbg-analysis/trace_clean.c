// Output clean-room's PackBits instruction stream for bit-level comparison.
#include "src/l2hc_native.c"
#include <stdio.h>

int main(void) {
    uint32_t sz = 0;
    AudioL2hcEncGetSize(&sz);
    void *buf = malloc(sz);
    void *enc = NULL;
    AudioL2hcEncInit(&enc, buf, sz);
    L2hcEncParam p; memset(&p, 0, sizeof(p));
    p.sample_rate = 96000; p.bps = 24; p.channels = 2;
    p.frame_samples = 960; p.bitrate_kbps = 320;
    AudioL2hcEncSetParam(enc, &p);
    static uint8_t pcm[1920*2*3];
    for (int i = 0; i < 960; i++) {
        double t = (double)i / 96000;
        double sl = sin(2.0*M_PI*440.0*t)*0.5 + sin(2.0*M_PI*1200.0*t)*0.3;
        double sr = cos(2.0*M_PI*440.0*t)*0.5 + cos(2.0*M_PI*800.0*t)*0.3;
        int32_t vl=(int32_t)(sl*8388600.0), vr=(int32_t)(sr*8388600.0);
        pcm[i*6]=vl&0xff;pcm[i*6+1]=(vl>>8)&0xff;pcm[i*6+2]=(vl>>16)&0xff;
        pcm[i*6+3]=vr&0xff;pcm[i*6+4]=(vr>>8)&0xff;pcm[i*6+5]=(vr>>16)&0xff;
    }
    L2hcEncIo io={0}; io.in_buffer=pcm; io.in_bytes=960*2*3;
    static uint8_t out[16384]; io.out_buffer=out;
    g_trace_n=0;
#if TRACE_FORCE_HW
    { L2hcEncoderState *st=(L2hcEncoderState*)enc;
      st->global_gain=-8; st->frac_gain=5; st->ms_flag=1; st->band_table_idx=1; }
#endif
    AudioL2hcEncApply(enc, &io);
    printf("CLEAN_TRACE:");
    for (int i=0;i<g_trace_n;i++) printf("%llx/%d,",(unsigned long long)g_trace_val[i],g_trace_len[i]);
    printf("\nTRACE_N=%d\n", g_trace_n);
    return 0;
}
