// Dump clean-room exact bit count at various gain values for 96k frame.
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
    // Run full encode to populate spectrum/sf
    // Replicate clean PCM->float conversion (from AudioL2hcEncApply :1060-1075)
    printf("CLEAN_TIME:");
    for (int i = 0; i < N; i++) {
        int32_t v = ((int32_t)pcm[i*6]<<8) | ((int32_t)pcm[i*6+1]<<16) | ((int32_t)(int8_t)pcm[i*6+2]<<24);
        float s = (float)(v >> 8);
        printf("%.0f,", s);
    }
    printf("\n");
    L2hcEncIo io = {0};
    io.in_buffer = pcm; io.in_bytes = N*2*3;
    static uint8_t out[16384];
    io.out_buffer = out;
    int rc = AudioL2hcEncApply(enc, &io);
    printf("Auto: gain=%d frac=%d ms=%d band=%d\n", st->global_gain, st->frac_gain, st->ms_flag, st->band_table_idx);
    printf("Auto exact_bits after encode: need recompute\n");
    printf("CLEAN_BITDEPTH_auto:");
    for (int b=0;b<32;b++) printf("%d,", st->bit_depths[0][b]);
    printf("\nCLEAN_QUANTSCALE_auto:");
    for (int b=0;b<32;b++) printf("%d,", st->quant_scale[0][b]);
    printf("\nCLEAN_SF0:");
    for (int b=0;b<32;b++) printf("%d,", st->scale_factors[0][b]);
    printf("\n");
    // Force different gains and count bits
    int saved_g = st->global_gain, saved_f = st->frac_gain;
    for (int g = -8; g <= 15; g += 2) {
        st->global_gain = g; st->frac_gain = 0;
        for (int ch = 0; ch < st->channels; ch++) quantize_spectrum(st, ch);
        int bits = count_frame_exact_bits(st);
        if (g == -8) {
            printf("BD_at_gain8:"); for(int b=0;b<32;b++) printf("%d,", st->bit_depths[0][b]); printf("\n");
            printf("SF_at_gain8:"); for(int b=0;b<32;b++) printf("%d,", st->scale_factors[0][b]); printf("\n");
            int nz=0,sum=0,mx=0;
            for (int k=0;k<960;k++){int v=st->q_mdct[0][k]; if(v)nz++; sum+=v; if(v>mx)mx=v;}
            printf("CLEAN_QSTAT gain=-8 nonzero=%d/960 sum=%d max=%d\n", nz,sum,mx);
            printf("CLEAN_QVALS:"); for(int k=0;k<40;k++)printf("%d,",st->q_mdct[0][k]); printf("\n");
        }
        printf("CLEAN_BITS gain=%2d -> %d bits\n", g, bits);
    }
    st->global_gain = saved_g; st->frac_gain = saved_f;
    return 0;
}
