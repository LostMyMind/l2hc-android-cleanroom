// Generate a clean-room encoded 96k frame for a given phase (compile-time macro).
// Usage: gen_frame <out_frame.bin>
#include "src/l2hc_native.c"
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: gen_frame <out>\n"); return 2; }
    uint32_t sz = 0;
    AudioL2hcEncGetSize(&sz);
    void *buf = malloc(sz);
    void *enc = NULL;
    AudioL2hcEncInit(&enc, buf, sz);
    L2hcEncoderState *st = (L2hcEncoderState *)enc;
    L2hcEncParam p; memset(&p, 0, sizeof(p));
    int rate = argc > 3 ? atoi(argv[3]) : 96000;
    int N = argc > 4 ? atoi(argv[4]) : 960;
    p.sample_rate = rate; p.bps = 24; p.channels = 2;
    p.frame_samples = N; p.bitrate_kbps = 320;
    AudioL2hcEncSetParam(enc, &p);

    
    static uint8_t pcm[1920*2*3];
    for (int i = 0; i < N; i++) {
        double t = (double)i / rate;
        double sl, sr;
        if (getenv("TEST_SIGNAL") && atoi(getenv("TEST_SIGNAL"))==2) {
            sl = sin(2.0*M_PI*330.0*t)*0.4 + sin(2.0*M_PI*2500.0*t)*0.25;
            sr = cos(2.0*M_PI*660.0*t)*0.35 + cos(2.0*M_PI*1800.0*t)*0.2;
        } else {
            sl = sin(2.0*M_PI*440.0*t)*0.5 + sin(2.0*M_PI*1200.0*t)*0.3;
            sr = cos(2.0*M_PI*440.0*t)*0.5 + cos(2.0*M_PI*800.0*t)*0.3;
        }
        int32_t vl = (int32_t)(sl*8388600.0), vr = (int32_t)(sr*8388600.0);
        pcm[i*6]=vl&0xff; pcm[i*6+1]=(vl>>8)&0xff; pcm[i*6+2]=(vl>>16)&0xff;
        pcm[i*6+3]=vr&0xff; pcm[i*6+4]=(vr>>8)&0xff; pcm[i*6+5]=(vr>>16)&0xff;
    }
    L2hcEncIo io = {0};
    io.in_buffer = pcm; io.in_bytes = N*2*3;
    static uint8_t out[16384];
    io.out_buffer = out;
    int rc = AudioL2hcEncApply(enc, &io);
    printf("CLEANSPEC:"); for(int k=0;k<960;k++) printf("%.1f,", st->mdct_buf[0][k]); printf("\n");
    printf("BANDIDX:%d\n", st->band_table_idx);
    fprintf(stderr,"SCALEF:"); for(int ch=0;ch<2;ch++){fprintf(stderr,"C%d:",ch);for(int b=0;b<32;b++)fprintf(stderr,"%d,",st->scale_factors[ch][b]);}
    fprintf(stderr,"CH1Q:"); for(int k=0;k<960;k++) fprintf(stderr,"%d,",st->q_mdct[1][k]); fprintf(stderr,"\n");
    fprintf(stderr,"CH0Q:"); for(int k=0;k<960;k++) fprintf(stderr,"%d,",st->q_mdct[0][k]); fprintf(stderr,"\n");
    printf("ENC rc=%d out=%d gain=%d frac=%d band=%d ms=%d phase=%d\n",
        rc, io.out_bytes, st->global_gain, st->frac_gain, st->band_table_idx, st->ms_flag,
        CLEANROOM_FIX_96K_PHASE ? CLEANROOM_FIX_96K_PHASE : 480);
    //printf("MDBUF:");
    //for (int k = 0; k < 960; k++) printf("%.2f,", st->mdct_buf[0][k]);
    //printf("\n");
    FILE* f = fopen(argv[1], "wb");
    fwrite(out, 1, io.out_bytes, f);
    fclose(f);
    return 0;
}
