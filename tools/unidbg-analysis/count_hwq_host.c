// Inject Huawei's q[] and bitdepth[] into clean-room state and measure
// clean's count_frame_exact_bits to isolate bit-count model differences.
#include "src/l2hc_native.c"
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: count_hwq <hw_q.csv>\n"); return 2; }
    FILE* f = fopen(argv[1], "r");
    int q[960];
    for (int i = 0; i < 960; i++) fscanf(f, "%d,", &q[i]);
    fclose(f);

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

    // Huawei bitdepth[] from hook (gain=-8, ch1)
    int16_t hw_bd[32] = {10,11,11,13,10,12,9,8,6,5,5,4,3,3,2,2,2,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0};
    // inject q into both channels (ch1 is what we dumped)
    for (int ch = 0; ch < 2; ch++) {
        for (int k = 0; k < 960; k++) {
            st->q_mdct[ch][k] = q[k];
            st->q_sign[ch][k] = (q[k] > 0) ? 1 : 0;
        }
        for (int b = 0; b < 32; b++) {
            st->bit_depths[ch][b] = hw_bd[b];
            st->scale_factors[ch][b] = 18; // approx
        }
    }
    st->band_table_idx = 1;
    st->diff_sf_flag = 1;
    st->global_gain = -8;
    st->frac_gain = 0;

    int bits = count_frame_exact_bits(st);
    printf("CLEAN_COUNT_ON_HWQ = %d bits (Huawei CountBitsExact = 1473)\n", bits);
    // Generate frame with injected q/bitdepth using Huawei's actual SF/gain
    // Set scale factors to approximate Huawei (sf = bd + gain_abs = bd + 8)
    for (int ch = 0; ch < 2; ch++)
        for (int b = 0; b < 32; b++)
            st->scale_factors[ch][b] = hw_bd[b] + 8;
    st->global_gain = -8;
    L2hcBitWriter bw; bw_init(&bw);
    pack_frame(st, &bw);
    static uint8_t frame[16384];
    int nb = (bw.total_bits + 7) / 8;
    if (nb > 400) nb = 400;
    bw_flush(&bw, frame, nb);
    FILE* of = fopen("/tmp/hwq_frame.bin", "wb");
    fwrite(frame, 1, nb, of); fclose(of);
    printf("FRAME bytes=%d\n", nb);
    return 0;
}
