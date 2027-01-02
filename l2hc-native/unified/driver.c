// Host-side clean encoder driver, parameterized by sample rate / frame size.
// Usage: gen_frame_sr <pcmIn> <bitstreamOut> [frames] [bitrate_kbps] [sample_rate] [frame_samples]
// Defaults: frames=1, br=320, rate=96000, N=960 (backward compatible with gen_frame_br).
#include "src/l2hc_native.c"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: gen_frame_sr <pcmIn> <out> [frames] [br] [rate] [N]\n"); return 2; }
    const char *pcmPath = argv[1], *outPath = argv[2];
    int frames = argc > 3 ? atoi(argv[3]) : 1;
    int br     = argc > 4 ? atoi(argv[4]) : 320;
    int rate   = argc > 5 ? atoi(argv[5]) : 96000;
    int N      = argc > 6 ? atoi(argv[6]) : 960;
    const int per = N * 2 * 3;

    FILE *fp = fopen(pcmPath, "rb");
    if (!fp) { printf("cannot open %s\n", pcmPath); return 3; }
    static uint8_t all[1920 * 2 * 3 * 64];
    int total = (int)fread(all, 1, sizeof(all), fp);
    fclose(fp);
    if (total < per) { printf("pcm too short: %d\n", total); return 4; }

    uint32_t sz = 0;
    AudioL2hcEncGetSize(&sz);
    void *buf = malloc(sz);
    void *enc = NULL;
    AudioL2hcEncInit(&enc, buf, sz);
    L2hcEncParam p __attribute__((aligned(8))); memset(&p, 0, sizeof(p));
    p.sample_rate = rate; p.bps = 24; p.channels = 2;
    p.frame_samples = (int16_t)N; p.bitrate_kbps = br;
    int sprc = AudioL2hcEncSetParam(enc, &p);
    if (sprc != 0) { printf("SetParam rc=%d\n", sprc); return 5; }

    L2hcEncIo io = {0};
    static uint8_t out[16384];
    io.out_buffer = out;
    FILE *fo = fopen(outPath, "wb");

    for (int f = 0; f < frames; f++) {
        memset(out, 0, sizeof(out));
        io.in_buffer = all + (size_t)f * per;
        io.in_bytes = per;
        int rc = AudioL2hcEncApply(enc, &io);
        fwrite(out, 1, io.out_bytes, fo);
        printf("F%d rc=%d out=%d\n", f, rc, io.out_bytes);
    }
    fclose(fo);
    return 0;
}
