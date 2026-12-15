// Host-side clean encoder driver with multi-signal support (sig1/sig2/drum/noise).
// Mirrors GfDecisionProbe.fill exactly so clean gain decisions can be compared
// against Huawei oracle under identical input. Compile the src/l2hc_native.c
// directly (like gen_frame_host.c) with the desired 96k macros.
// Usage: gen_frame_auto <out.bin> [mode]
#include "src/l2hc_native.c"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static void fill(const char *mode, int rate, int N, int f, uint8_t *pcm) {
    unsigned seed = (unsigned)(1 + f);
    for (int i = 0; i < N; i++) {
        double t = (double)i / rate, sl, sr;
        if (mode && !strcmp(mode, "drum")) {
            double env = pow(fmax(0.0, sin(2.0 * M_PI * 2.0 * t)), 8.0);
            sl = sin(2.0 * M_PI * 60.0 * t) * env * 0.8 + sin(2.0 * M_PI * 1000.0 * t) * 0.15;
            sr = sl * 0.9;
        } else if (mode && !strcmp(mode, "noise")) {
            // xorshift for reproducibility across host/unidbg (different PRNG ok for gain study)
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            double a = ((double)(seed & 0xffff) / 65535.0) * 2.0 - 1.0;
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            double b = ((double)(seed & 0xffff) / 65535.0) * 2.0 - 1.0;
            sl = a * 0.5; sr = b * 0.5;
        } else if (mode && !strcmp(mode, "sig2")) {
            sl = sin(2.0*M_PI*330.0*t)*0.4 + sin(2.0*M_PI*2500.0*t)*0.25;
            sr = cos(2.0*M_PI*660.0*t)*0.35 + cos(2.0*M_PI*1800.0*t)*0.2;
        } else {
            sl = sin(2.0*M_PI*440.0*t)*0.5 + sin(2.0*M_PI*1200.0*t)*0.3;
            sr = cos(2.0*M_PI*440.0*t)*0.5 + cos(2.0*M_PI*1200.0*t)*0.3;
        }
        int32_t vl = (int32_t)(sl*8388600.0), vr = (int32_t)(sr*8388600.0);
        pcm[i*6]=vl&0xff; pcm[i*6+1]=(vl>>8)&0xff; pcm[i*6+2]=(vl>>16)&0xff;
        pcm[i*6+3]=vr&0xff; pcm[i*6+4]=(vr>>8)&0xff; pcm[i*6+5]=(vr>>16)&0xff;
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: gen_frame_auto <out.bin> [mode]\n"); return 2; }
    const char *mode = argc > 2 ? argv[2] : "sig1";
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
    static uint8_t pcm[1920*2*3];
    fill(mode, 96000, 960, 0, pcm);
    L2hcEncIo io = {0};
    io.in_buffer = pcm; io.in_bytes = 960*2*3;
    static uint8_t out[16384];
    io.out_buffer = out;
    int rc = AudioL2hcEncApply(enc, &io);
    printf("MODE=%s ENC rc=%d out=%d gg=%d frac=%d band=%d ms=%d sc0=%d sc1=%d\n",
        mode, rc, io.out_bytes, st->global_gain, st->frac_gain, st->band_table_idx,
        st->ms_flag, st->ch_scale[0], st->ch_scale[1]);
    FILE *f = fopen(argv[1], "wb");
    fwrite(out, 1, io.out_bytes, f);
    fclose(f);
    return 0;
}
