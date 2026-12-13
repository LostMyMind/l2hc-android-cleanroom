// Include the clean-room encoder directly and dump its internal scale_factors
// for the same deterministic PCM, to compare with Huawei's unidbg dump.
#include "src/l2hc_native.c"
#include <stdio.h>

int main(void) {
    uint32_t sz = 0;
    AudioL2hcEncGetSize(&sz);
    void *buf = malloc(sz);
    void *enc = NULL;
    AudioL2hcEncInit(&enc, buf, sz);
    L2hcEncoderState *st = (L2hcEncoderState *)enc;
    L2hcEncParam p; memset(&p, 0, sizeof(p));
    p.sample_rate = 96000; p.bps = 24; p.channels = 2;
    p.frame_samples = 960; p.bitrate_kbps = 320;
    AudioL2hcEncSetParam(enc, &p);

    int N = 960, rate = 96000;
    static uint8_t pcm[1920*2*3];
    for (int i = 0; i < N; i++) {
        double t = (double)i / rate;
        double sl = sin(2.0*M_PI*440.0*t)*0.5 + sin(2.0*M_PI*1200.0*t)*0.3;
        double sr = cos(2.0*M_PI*440.0*t)*0.5 + cos(2.0*M_PI*800.0*t)*0.3;
        int32_t vl = (int32_t)(sl*8388600.0), vr = (int32_t)(sr*8388600.0);
        pcm[i*6]=vl&0xff; pcm[i*6+1]=(vl>>8)&0xff; pcm[i*6+2]=(vl>>16)&0xff;
        pcm[i*6+3]=vr&0xff; pcm[i*6+4]=(vr>>8)&0xff; pcm[i*6+5]=(vr>>16)&0xff;
    }
    L2hcEncIo io = {0};
    io.in_buffer = pcm; io.in_bytes = N*2*3;
    static uint8_t out[16384];
    io.out_buffer = out;
    int rc = AudioL2hcEncApply(enc, &io);
    printf("Apply rc=%d out=%u\n", rc, io.out_bytes);
    printf("band_table_idx=%d gain=%d frac=%d ms=%d diffsf=%d\n",
        st->band_table_idx, st->global_gain, st->frac_gain, st->ms_flag, st->diff_sf_flag);
    for (int ch = 0; ch < 2; ch++) {
        printf("CLEAN_SF ch%d:", ch);
        for (int b = 0; b < 32; b++) printf("%d,", st->scale_factors[ch][b]);
        printf("\n");
    }
    printf("CLEAN_MDCT_FULL ch0:");
    for (int k = 0; k < 960; k++) printf("%.2f,", st->mdct_buf[0][k]);
    printf("\n");
    return 0;
}
