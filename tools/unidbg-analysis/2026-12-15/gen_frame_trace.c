// Host driver that dumps the exact bw_write sequence (val,nbits,bitpos) so it
// can be compared bit-for-bit with Huawei's PackBits64 hook (GfDecisionProbe).
// Compile with -DCLEANROOM_TRACE_BITS=1 plus the full 96k macro set.
#include "src/l2hc_native.c"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: gen_frame_trace <pcmIn> <out> [frames]\n"); return 2; }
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
        g_trace_n = 0;   /* reset bit-write trace each frame */
        io.in_buffer = all + (size_t)f * per;
        io.in_bytes = per;
        int rc = AudioL2hcEncApply(enc, &io);
        fwrite(out, 1, io.out_bytes, fo);
        L2hcEncoderState *st = (L2hcEncoderState *)enc;
        printf("F%d rc=%d out=%d gg=%d frac=%d band=%d ms=%d sc0=%d sc1=%d\n",
            f, rc, io.out_bytes, st->global_gain, st->frac_gain, st->band_table_idx,
            st->ms_flag, st->ch_scale[0], st->ch_scale[1]);
        int pos = 0;
        for (int i = 0; i < g_trace_n; i++) {
            fprintf(stderr, "PB @%d n=%d v=%llx\n", pos, g_trace_len[i],
                    (unsigned long long)g_trace_val[i]);
            pos += g_trace_len[i];
        }
    }
    fclose(fo);
    return 0;
}
