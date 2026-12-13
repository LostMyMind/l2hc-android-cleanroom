// Host-side frame-header dump for the 96k band-table single-variable experiment.
// Compiles third_party/l2hc-native/src/l2hc_native.c directly (no dlopen, no
// Android device needed). Uses the same deterministic PCM generator as
// bitmatch96.c so results are comparable to the Step 0 device-side baseline.
//
// Build (two variants):
//   clang -O2 -I include -I src band_dump_host.c src/l2hc_native.c -lm -o v0.exe
//   clang -O2 -DCLEANROOM_FIX_96K_BAND=1 ... -o v1.exe
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "l2hc_native.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void dump_header(const uint8_t *d, const char *tag) {
    uint32_t u = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) |
                 ((uint32_t)d[2] << 8)  | (uint32_t)d[3];
    int h7     = (int)((u >> 25) & 0x7f);
    int low    = (int)((u >> 24) & 1);
    int ms     = (int)((u >> 23) & 1);
    int gain   = (int)((u >> 18) & 0x1f) - 8;
    int frac   = (int)((u >> 15) & 7);
    int band   = (int)((u >> 12) & 7);
    int diffsf = (int)((u >> 11) & 1);
    printf("[%s] bytes=%02x %02x %02x %02x | header7=0x%02x sr=%u ch=%u fl=%u "
           "| low=%d ms=%d gain=%d frac=%d BAND=%d diffsf=%d\n",
           tag, d[0], d[1], d[2], d[3], h7,
           (unsigned)((h7 >> 3) & 3), (unsigned)((h7 >> 2) & 1), (unsigned)(h7 & 3),
           low, ms, gain, frac, band, diffsf);
}

int main(int argc, char **argv) {
    int rate = argc > 1 ? atoi(argv[1]) : 96000;
    int N    = argc > 2 ? atoi(argv[2]) : 960;
    int br   = argc > 3 ? atoi(argv[3]) : 320;
    if (N <= 0 || N > 1920) return 2;

    static uint8_t pcm[1920 * 2 * 3];
    for (int i = 0; i < N; i++) {
        double t  = (double)i / (double)rate;
        double sl = sin(2.0 * M_PI * 440.0 * t) * 0.5 + sin(2.0 * M_PI * 1200.0 * t) * 0.3;
        double sr = cos(2.0 * M_PI * 440.0 * t) * 0.5 + cos(2.0 * M_PI * 800.0 * t) * 0.3;
        int32_t vl = (int32_t)(sl * 8388600.0);
        int32_t vr = (int32_t)(sr * 8388600.0);
        pcm[i*6+0] = (uint8_t)(vl & 0xff);
        pcm[i*6+1] = (uint8_t)((vl >> 8) & 0xff);
        pcm[i*6+2] = (uint8_t)((vl >> 16) & 0xff);
        pcm[i*6+3] = (uint8_t)(vr & 0xff);
        pcm[i*6+4] = (uint8_t)((vr >> 8) & 0xff);
        pcm[i*6+5] = (uint8_t)((vr >> 16) & 0xff);
    }

    L2hcEncParam p; memset(&p, 0, sizeof(p));
    p.sample_rate = (uint32_t)rate; p.bps = 24; p.channels = 2;
    p.frame_samples = (int16_t)N; p.bitrate_kbps = (int16_t)br;

    uint32_t sz = 0;
    int rc = AudioL2hcEncGetSize(&sz);
    printf("CASE rate=%d frame=%d bitrate=%d | GetSize rc=%d sz=%u\n", rate, N, br, rc, sz);
    void *block = malloc(sz ? sz : 1); memset(block, 0, sz);
    void *enc = NULL;
    printf("Init rc=%d\n", AudioL2hcEncInit(&enc, block, sz));
    printf("SetParam rc=%d\n", AudioL2hcEncSetParam(enc, &p));

    static uint8_t out[16384];
    L2hcEncIo io; memset(&io, 0, sizeof(io));
    io.in_buffer = pcm; io.in_bytes = (uint32_t)(N * 2 * 3);
    io.out_buffer = out; io.out_bytes = sizeof(out);
    rc = AudioL2hcEncApply(enc, &io);
    printf("Apply rc=%d out_bytes=%d\n", rc, io.out_bytes);
    dump_header(out, "FRAME");
    free(block);
    return 0;
}
