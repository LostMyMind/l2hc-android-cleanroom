// Host-side clean encoder driver: read PCM from a FILE (byte-identical to the
// Huawei oracle input) and encode with the current l2hc_native.c under the
// desired 96k macros. This removes the PRNG mismatch that made the previous
// noise bit-exact comparison unreliable (oracle used java.util.Random, clean
// used xorshift). Compile with the SAME -D macro set used for the oracle build.
//
// Usage: gen_frame_fromfile <pcmIn> <bitstreamOut> [frames]
#include "src/l2hc_native.c"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: gen_frame_fromfile <pcmIn> <out> [frames]\n"); return 2; }
    const char *pcmPath = argv[1], *outPath = argv[2];
    int frames = argc > 3 ? atoi(argv[3]) : 1;
    const int N = 960, per = N * 2 * 3;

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
    L2hcEncParam p; memset(&p, 0, sizeof(p));
    p.sample_rate = 96000; p.bps = 24; p.channels = 2;
    p.frame_samples = 960; p.bitrate_kbps = 320;
    AudioL2hcEncSetParam(enc, &p);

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
        L2hcEncoderState *st = (L2hcEncoderState *)enc;
        printf("F%d rc=%d out=%d gg=%d frac=%d band=%d ms=%d sc0=%d sc1=%d\n",
            f, rc, io.out_bytes, st->global_gain, st->frac_gain, st->band_table_idx,
            st->ms_flag, st->ch_scale[0], st->ch_scale[1]);
    }
    fclose(fo);
    return 0;
}
