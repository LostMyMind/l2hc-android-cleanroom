// DECISIVE RECHECK: inject Huawei's EXACT final SF/BD/q/gain into clean
// packer, bypassing all estimation, to see if the bitstream becomes bit-exact.
#include "src/l2hc_native.c"
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: inject_exact <hw_q.csv> <out.bin>\n"); return 2; }
    FILE* f = fopen(argv[1], "r");
    int q[960];
    for (int i = 0; i < 960; i++) fscanf(f, "%d,", &q[i]);
    fclose(f);

    // Huawei exact final values (dumped via unidbg, 96k/960/320, ch1 final iter)
    int16_t hw_sf[32]  = {18,19,19,21,18,20,17,16,14,13,13,12,11,11,10,10,10,9,9,9,9,8,8,8,8,8,7,7,7,7,7,7};
    int16_t hw_bd[32]  = {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,0,0,0,0,0,0};
    int16_t hw_sc[32]  = {12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,13,13,12,12,12,12};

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

    for (int ch = 0; ch < 2; ch++) {
        for (int k = 0; k < 960; k++) {
            st->q_mdct[ch][k] = q[k];
            st->q_sign[ch][k] = (q[k] > 0) ? 1 : 0;
        }
        for (int b = 0; b < 32; b++) {
            st->scale_factors[ch][b] = hw_sf[b];
            st->bit_depths[ch][b] = hw_bd[b];
            st->quant_scale[ch][b] = hw_sc[b];
        }
    }
    st->band_table_idx = 1;
    st->diff_sf_flag = 1;
    st->global_gain = -8;   // frame-header gain as dumped
    st->frac_gain = 5;      // Huawei final frac_gain (bit-level diff)
    st->ms_flag = 1;        // Huawei uses M/S stereo (bit-level diff)

    L2hcBitWriter bw; bw_init(&bw);
    pack_frame(st, &bw);
    static uint8_t frame[16384];
    int nb = (bw.total_bits + 7) / 8;
    if (nb > 400) nb = 400;
    bw_flush(&bw, frame, nb);
    FILE* of = fopen(argv[2], "wb");
    fwrite(frame, 1, nb, of); fclose(of);
    printf("INJECT frame bytes=%d gain=%d\n", nb, st->global_gain);
    return 0;
}
