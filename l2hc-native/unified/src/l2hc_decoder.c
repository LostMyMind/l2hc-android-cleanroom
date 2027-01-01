/*
 * L2HC clean-room decoder (native C).
 * Public ABI matching Huawei libl2hcV2 decoder symbols.
 *
 * Developed by 极昼D.
 * SPDX-License-Identifier: MIT
 */
#include "l2hc_native.h"
#include "l2hc_tables.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define L2HC_DEC_STATE_MAGIC 0x49825349u
#define L2HC_DEC_STATE_GUARD 0x5A5A5A5Au
#define L2HC_DEC_MAX_N 960

/* Huawei's decoder keeps a process-global PCM delay line in .bss that is
 * shared by all decoder instances and is not cleared by AudioL2hcDecInit.
 * Mirror that behaviour exactly: each frame loads 4*N floats from this
 * buffer into the state PCM area before IMDCT/window-add, stores them back
 * before output, then shifts both state and global windows left by N. */
float g_l2hc_dec_pcm[2][2 * L2HC_DEC_MAX_N];
typedef struct {
    uint32_t magic;
    uint32_t guard;
    uint16_t reinit_flags;
    uint16_t reserved_pad;
    int32_t sample_rate;
    int16_t bits;
    int16_t channels;
    int16_t frame_samples;
    int16_t mode;
    int32_t cur_rate;
    int16_t cur_channels;
    int16_t cur_bits;
    int16_t cur_n;
    int16_t cur_mode;
    int32_t q[2][L2HC_DEC_MAX_N];
    int16_t sgn[2][L2HC_DEC_MAX_N];
    float res[2][L2HC_DEC_MAX_N];
    float spec[2][L2HC_DEC_MAX_N];
    float imdct[2][2 * L2HC_DEC_MAX_N];
    float pcm[2][2 * L2HC_DEC_MAX_N];
    void *legacy_ctx;
} L2hcDecoderState;

extern int l2hc_dec_legacy_frame(void **ctx_slot, float *global_pcm, int rate,
                                 int ch, int N, int bits, uint8_t *out,
                                 const uint8_t *in, int in_bytes, int algo, int mode);
extern float *l2hc_dec_shared_pcm_get(void **ctx_slot);
extern uint8_t *l2hc_dec_shared_temp_get(void **ctx_slot);
extern void l2hc_dec_shared_sync_format(void **ctx_slot, int rate, int ch,
                                        int N, int bits, int force);

typedef struct {
    const uint8_t *buf;
    int total_bits;
    int avail_bits;
    int bitpos;
} DecBitReader;

static inline uint32_t br_read_at(const DecBitReader *br, int start, int n) {
    if (n <= 0) return 0;
    /* Fast path: collect whole runs from each touched byte instead of
     * testing/masking every bit. Bytes are only read inside the same
     * ceil(in_bytes / 8) padded region as Huawei's BytesToWords(). */
    if (n <= 32 && start >= 0 && start + n <= br->avail_bits) {
        uint32_t v = 0;
        int pos = start, left = n;
        while (left > 0) {
            int byte_idx = pos >> 3;
            int bit_off = pos & 7;
            int take = 8 - bit_off;
            if (take > left) take = left;
            uint32_t chunk = ((uint32_t)br->buf[byte_idx] >>
                              (8 - bit_off - take)) & ((1u << take) - 1u);
            v = (v << take) | chunk;
            pos += take;
            left -= take;
        }
        return v;
    }
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        int p = start + i;
        uint32_t bit = 0;
        if (p < br->avail_bits && p >= 0)
            bit = (br->buf[p >> 3] >> (7 - (p & 7))) & 1u;
        v = (v << 1) | bit;
    }
    return v;
}

static inline uint32_t br_read(DecBitReader *br, int n) {
    uint32_t v = br_read_at(br, br->bitpos, n);
    br->bitpos += n;
    return v;
}

static inline int32_t q_shift_or(int msb, int shift, uint32_t extra) {
    /* Huawei computes (uint64_t)(uint16_t)msb << shift (AArch64 lsl x)
     * and then truncates to 32 bits when storing q.  With shift >= 32
     * the shifted term vanishes in the low 32 bits; a C int << shift is
     * undefined and clang emits a 32-bit lsl whose shift is taken mod 32,
     * which corrupted q on low-bitrate bands with qs > 34. */
    uint64_t hi = (uint64_t)(uint32_t)msb << (shift & 63);
    return (int32_t)(uint32_t)(hi | extra);
}
static int huff_decode(DecBitReader *br, const int16_t *tab, int nsym) {
    int maxlen = 0;
    for (int s = 0; s < nsym; s++) {
        int len = tab[s * 3 + 2];
        if (len > maxlen) maxlen = len;
    }
    if (maxlen <= 32) {
        /* Peek all possible prefix bits once, then advance only by the
         * matched code length (or maxlen on a miss), matching the original
         * one-bit-at-a-time state progression exactly. */
        uint32_t bits = br_read_at(br, br->bitpos, maxlen);
        for (int len = 1; len <= maxlen; len++) {
            uint32_t acc = bits >> (maxlen - len);
            for (int s = 0; s < nsym; s++) {
                if (tab[s * 3 + 2] == len &&
                    ((uint32_t)tab[s * 3 + 1] == acc)) {
                    br->bitpos += len;
                    return s;
                }
            }
        }
        br->bitpos += maxlen;
        return 0;
    }
    uint32_t acc = 0;
    for (int len = 1; len <= maxlen; len++) {
        acc = (acc << 1) | br_read(br, 1);
        for (int s = 0; s < nsym; s++)
            if (tab[s * 3 + 2] == len && ((uint32_t)tab[s * 3 + 1] == acc)) return s;
    }
    return 0;
}

#define hw_mdct960 hw_dec_mdct960_unused
#include "hw_mdct480.h"
#undef hw_mdct960

static void hw_dec_fft240(float *data) {
    float re[240], im[240], work[480];
    hw480_permute(data, re, im, 240);
    hw_fft10(24, re, im);
    double bre = 1.0, bim = 0.0;
    const double WR0 = 0.996917333733128, WI0 = -0.07845909572784494;
    for (int g0 = 0; g0 < 10; g0++) {
        double tr[10], ti[10], pbre = 1.0, pbim = 0.0;
        for (int u = 0; u < 10; u++) {
            tr[u] = pbre; ti[u] = pbim;
            double nb = pbre * bre - pbim * bim, ni = pbim * bre + pbre * bim;
            pbre = nb; pbim = ni;
        }
        for (int it = 0; it < 3; it++)
            tw_10x8_exact(g0 + 80 * it, g0, tr, ti, re, im);
        double nb = bre * WR0 - bim * WI0, ni = bim * WR0 + bre * WI0;
        bre = nb; bim = ni;
    }
    const double WR1 = 0.9996573249755573, WI1 = -0.02617694830787315;
    bre = 1.0; bim = 0.0;
    for (int g = 0; g < 80; g++) {
        double tr[3], ti[3], pbre = 1.0, pbim = 0.0;
        for (int u = 0; u < 3; u++) {
            tr[u] = pbre; ti[u] = pbim;
            double nb = pbre * bre - pbim * bim, ni = pbim * bre + pbre * bim;
            pbre = nb; pbim = ni;
        }
        tw_80x3_exact(g, tr, ti, re, im, work);
        double nb = bre * WR1 - bim * WI1, ni = bim * WR1 + bre * WI1;
        bre = nb; bim = ni;
    }
    memcpy(data, work, sizeof(work));
}

static void hw_dec_fft480(float *data) {
    float re[480], im[480], work[960];
    hw_fft480(data, re, im, work, 0);
    memcpy(data, work, sizeof(work));
}

static void hw_imdct_exact(float *out, const float *coef, int N, const float *tw) {
    float work[L2HC_DEC_MAX_N];
    for (int i = 0; i < N; i += 2) {
        float s0 = coef[N - 1 - i];
        float s1 = coef[i];
        float s2 = tw[i];
        float s3 = tw[i + 1];
        float s5 = -s0;
        float s4 = s1 * s2;
        float s1b = s1 * s3;
        float s0b = s0 * s2;
        float s2b = s3 * s5;
        work[i] = s2b - s4;
        work[i + 1] = s1b - s0b;
    }
    if (N == 960) hw_dec_fft480(work);
    else hw_dec_fft240(work);
    int F = N >> 1;
    /* Loop A: w9 = 0,2,... < F */
    for (int w9 = 0; w9 < F; w9 += 2) {
        float s0 = work[w9];
        float s1 = work[w9 + 1];
        float s2 = tw[w9];
        float s3 = tw[w9 + 1];
        float s4 = s0 * s2;
        float s5 = s1 * s3;
        s4 = s4 + s5;
        out[(N + (N >> 1)) - 1 - w9] = s4; /* 1.5N - 1 - w9 */
        out[(N + (N >> 1)) + w9] = s4;     /* 1.5N + w9 */
        s0 = s0 * s3;
        s1 = s1 * s2;
        s0 = s0 - s1;
        out[F + w9] = s0;
        out[F - 1 - w9] = -s0;
    }
    /* Loop B: w8 = F, F+2, ... N-2 */
    int w10 = (N * 5) >> 1; /* 2.5N */
    for (int w8 = F; w8 < N; w8 += 2) {
        float s0 = work[w8];
        float s1 = work[w8 + 1];
        float s2 = tw[w8];
        float s3 = tw[w8 + 1];
        float s4 = s0 * s2;
        float s5 = s1 * s3;
        s4 = s4 + s5;
        out[(N + (N >> 1)) - 1 - w8] = s4; /* 1.5N -1 - w8 */
        out[w8 - F] = -s4;
        s0 = s0 * s3;
        s1 = s1 * s2;
        s0 = s0 - s1;
        out[w8 + F] = s0;
        out[w10 - 1 - w8] = s0;
    }
}
static void unpack_sf_ch(DecBitReader *br, int16_t *sf, int bands, int diff_flag) {
    if (diff_flag) {
        sf[0] = (int16_t)((int)br_read(br, 5) - 8);
        for (int b = 1; b < bands; b++) {
            int mag = huff_decode(br, HUF_ENC_DIFF_SF, 7);
            int delta = 0;
            if (mag > 0) delta = br_read(br, 1) ? mag : -mag;
            sf[b] = (int16_t)(sf[b - 1] + delta);
        }
    } else {
        for (int b = 0; b < bands; b++) sf[b] = (int16_t)((int)br_read(br, 5) - 8);
    }
}

static const int16_t *huf_1tup_tab(int id) {
    switch (id & 3) {
    case 0: return HUF_ENC_1TUP_THREE_1;
    case 1: return HUF_ENC_1TUP_THREE_2;
    case 2: return HUF_ENC_1TUP_THREE_3;
    default: return HUF_ENC_1TUP_THREE_4;
    }
}
static const int16_t *huf_2tup_tab(int id) {
    switch (id & 3) {
    case 0: return HUF_ENC_2TUP_TWO_1;
    case 1: return HUF_ENC_2TUP_TWO_2;
    case 2: return HUF_ENC_2TUP_TWO_3;
    default: return HUF_ENC_2TUP_TWO_4;
    }
}
static const int16_t *huf_4tup_tab(int id) {
    switch (id & 3) {
    case 0: return HUF_ENC_4TUP_ONE_1;
    case 1: return HUF_ENC_4TUP_ONE_2;
    case 2: return HUF_ENC_4TUP_ONE_3;
    default: return HUF_ENC_4TUP_ONE_4;
    }
}
static void unpack_common_payload(DecBitReader *br, int bit_limit, int channels, int N, int bands,
                                  const int16_t edges[2][33],
                                  const int16_t qs[2][32],
                                  int low_br,
                                  const int t4idx[2], const int t2idx[2], const int t1idx[2],
                                  int32_t q[2][960], int16_t sgn[2][960]) {
    for (int ch = 0; ch < channels; ch++) {
        const int16_t *ed = edges[ch];
        const int16_t *t4 = huf_4tup_tab(t4idx[ch]);
        const int16_t *t2 = huf_2tup_tab(t2idx[ch]);
        const int16_t *t1 = huf_1tup_tab(t1idx[ch]);
        int32_t *qc = q[ch];
        int16_t *sc = sgn[ch];
        for (int i = 0; i < N; i++) { qc[i] = 0; sc[i] = 0; }

        if (low_br) {
            for (int b = 0; b < bands; b++) {
                if (qs[ch][b] < 3) continue;
                int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                int shift = qs[ch][b] - 3;
                for (int k = s; k < e; k++) {
                    if (br->bitpos >= bit_limit) break;
                    int msb = huff_decode(br, t1, 8);
                    int val = (shift > 0) ? q_shift_or(msb, shift, br_read(br, shift)) : msb;
                    qc[k] = val;
                    if (val > 0) sc[k] = br_read(br, 1) ? 1 : -1;
                }
                if (br->bitpos >= bit_limit) break;
            }
            {
                int cnt = 0, pk[2] = {0, 0}, stop = 0;
                for (int b = 0; b < bands && !stop; b++) {
                    if (qs[ch][b] != 2) continue;
                    int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                    for (int k = s; k < e; k++) {
                        if (br->bitpos >= bit_limit) { stop = 1; break; }
                        pk[cnt++] = k;
                        if (cnt == 2) {
                            int sym = huff_decode(br, t2, 16);
                            qc[pk[0]] = (sym >> 2) & 3;
                            qc[pk[1]] = sym & 3;
                            for (int j = 0; j < 2; j++)
                                if (qc[pk[j]] > 0) sc[pk[j]] = br_read(br, 1) ? 1 : -1;
                            cnt = 0;
                            if (br->bitpos >= bit_limit) { stop = 1; break; }
                        }
                    }
                }
                if (cnt == 1 && br->bitpos < bit_limit) {
                    qc[pk[0]] = (int)br_read(br, 2);
                    if (qc[pk[0]] > 0) sc[pk[0]] = br_read(br, 1) ? 1 : -1;
                }
            }
            {
                int cnt = 0, pk[4] = {0, 0, 0, 0}, stop = 0;
                for (int b = 0; b < bands && !stop; b++) {
                    if (qs[ch][b] != 1) continue;
                    int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                    for (int k = s; k < e; k++) {
                        if (br->bitpos >= bit_limit) { stop = 1; break; }
                        pk[cnt++] = k;
                        if (cnt == 4) {
                            int sym = huff_decode(br, t4, 16);
                            for (int j = 0; j < 4; j++) {
                                qc[pk[j]] = (sym >> (3 - j)) & 1;
                                if (qc[pk[j]]) sc[pk[j]] = br_read(br, 1) ? 1 : -1;
                            }
                            cnt = 0;
                            if (br->bitpos >= bit_limit) { stop = 1; break; }
                        }
                    }
                }
                if (cnt > 0 && br->bitpos < bit_limit) {
                    for (int j = 0; j < cnt; j++)
                        qc[pk[j]] = (int)br_read(br, 1);
                    for (int j = 0; j < cnt; j++)
                        if (qc[pk[j]] > 0) sc[pk[j]] = br_read(br, 1) ? 1 : -1;
                }
            }
        } else {
            for (int b = 0; b < bands; b++) {
                if (qs[ch][b] < 3) continue;
                int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                int shift = qs[ch][b] - 3;
                for (int k = s; k < e; k++) {
                    int msb = huff_decode(br, t1, 8);
                    qc[k] = (shift > 0) ? (int32_t)((uint32_t)msb << (shift & 31)) : msb;
                }
            }
            for (int b = 0; b < bands; b++) {
                if (qs[ch][b] < 3) continue;
                int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                int shift = qs[ch][b] - 3;
                if (shift > 0)
                    for (int k = s; k < e; k++) qc[k] |= (int32_t)(uint32_t)br_read(br, shift);
            }
            {
                int cnt = 0, pk[2] = {0, 0};
                for (int b = 0; b < bands; b++) {
                    if (qs[ch][b] != 2) continue;
                    int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                    for (int k = s; k < e; k++) {
                        pk[cnt++] = k;
                        if (cnt == 2) {
                            int sym = huff_decode(br, t2, 16);
                            qc[pk[0]] = (sym >> 2) & 3;
                            qc[pk[1]] = sym & 3;
                            cnt = 0;
                        }
                    }
                }
                if (cnt == 1) qc[pk[0]] = (int)br_read(br, 2);
            }
            {
                int cnt = 0, pk[4] = {0, 0, 0, 0};
                for (int b = 0; b < bands; b++) {
                    if (qs[ch][b] != 1) continue;
                    int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                    for (int k = s; k < e; k++) {
                        pk[cnt++] = k;
                        if (cnt == 4) {
                            int sym = huff_decode(br, t4, 16);
                            for (int j = 0; j < 4; j++) qc[pk[j]] = (sym >> (3 - j)) & 1;
                            cnt = 0;
                        }
                    }
                }
                for (int j = 0; j < cnt; j++) qc[pk[j]] = (int)br_read(br, 1);
            }
            for (int b = 0; b < bands; b++) {
                if (qs[ch][b] <= 0) continue;
                int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
                for (int k = s; k < e; k++)
                    if (qc[k] > 0) sc[k] = br_read(br, 1) ? 1 : -1;
            }
        }
    }
}
static void unpack_residual(DecBitReader *br, int bit_limit,
                            int channels, int N, int bands,
                            const int16_t edges[2][33],
                            const int16_t sf[2][32],
                            const int16_t qs[2][32],
                            int32_t q[2][960], int16_t sgn[2][960], float res[2][960]) {
    if (br->bitpos >= bit_limit) return;
    int peak_band = 0, max_sf = -1000;
    for (int b = 0; b < bands; b++)
        for (int ch = 0; ch < channels; ch++)
            if (sf[ch][b] > max_sf) { max_sf = sf[ch][b]; peak_band = b; }
    int total = bands * channels;
    int ranked[64], prio[64];
    for (int b = 0; b < bands; b++) {
        int dist = abs(b - peak_band);
        for (int ch = 0; ch < channels; ch++) {
            int idx = b * channels + ch;
            ranked[idx] = idx;
            prio[idx] = (qs[ch][b] == 0) ? (bands - dist) : -dist;
        }
    }
    for (int i = 0; i < total - 1; i++)
        for (int j = 0; j < total - 1 - i; j++)
            if (prio[j] < prio[j + 1]) {
                int t = prio[j]; prio[j] = prio[j + 1]; prio[j + 1] = t;
                t = ranked[j]; ranked[j] = ranked[j + 1]; ranked[j + 1] = t;
            }
    for (int r = 0; r < total && br->bitpos < bit_limit; r++) {
        int idx = ranked[r];
        int ch = idx % channels;
        int b = idx / channels;
        int s = edges[ch][b], e = edges[ch][b + 1]; if (e > N) e = N;
        if (qs[ch][b] <= 0) {
            for (int k = s; k < e && br->bitpos < bit_limit; k++) {
                int bit = (int)br_read(br, 1);
                res[ch][k] = bit ? 0.5f : 0.0f;
                if (bit && br->bitpos < bit_limit) {
                    int sb = (int)br_read(br, 1);
                    sgn[ch][k] = sb ? 1 : -1;
                }
            }
        } else {
            float frac = (qs[ch][b] == 1) ? 0.125f : 0.0f;
            for (int k = s; k < e && br->bitpos < bit_limit; k++) {
                if (q[ch][k] == 0) continue;
                int bit = (int)br_read(br, 1);
                res[ch][k] = frac + (bit ? 0.25f : -0.25f);
            }
        }
    }
}

static void dec_sns1(int16_t sf[2][32], int channels, int bands, int ms_flag,
                    int16_t dradj[2][32]) {
    int16_t t[2][32];
    for (int ch = 0; ch < channels; ch++)
        for (int b = 0; b < bands; b++) t[ch][b] = sf[ch][b];
    if (channels >= 2) {
        float factor = (ms_flag == 0) ? 0.5f : 0.75f;
        for (int b = 0; b < bands; b++) {
            int a = t[0][b], c = t[1][b];
            if (a > c) {
                int d = (int)(factor * (float)(a - c));
                t[1][b] = (int16_t)(a - d);
            } else if (c > a) {
                int d = (int)(factor * (float)(c - a));
                t[0][b] = (int16_t)(c - d);
            }
        }
    }
    for (int ch = 0; ch < channels; ch++) {
        int sum = 0;
        for (int b = 0; b < bands; b++) sum += t[ch][b];
        sum = (int16_t)sum;
        int avg = (int)(sum / bands) + 1;
        avg = (int16_t)avg;
        for (int b = 0; b < bands; b++) {
            int v = t[ch][b];
            float f = (avg < v) ? 0.375f : 0.25f;
            int left, right;
            if (b == 0) left = v - 2;
            else left = t[ch][b - 1];
            if (b == bands - 1) right = v - 2;
            else right = t[ch][b + 1];
            int cl = left - v; if (cl < 0) cl = 0;
            int cr = right - v; if (cr < 0) cr = 0;
            float res = (float)v + f * (float)cl + f * (float)cr;
            t[ch][b] = (int16_t)(int)res;
        }
        sum = 0;
        for (int b = 0; b < bands; b++) sum += t[ch][b];
        sum = (int16_t)sum;
        avg = (int)(sum / bands) + 1;
        avg = (int16_t)avg;
        double davg = (double)avg;
        for (int b = 0; b < bands; b++) {
            int v = t[ch][b];
            double d;
            if (avg < v) d = davg + (double)(v - avg) * 0.375;
            else d = davg + (double)(avg - v) * -0.5;
            t[ch][b] = (int16_t)(int64_t)d;
        }
    }
    for (int ch = 0; ch < channels; ch++)
        for (int b = 0; b < bands; b++)
            dradj[ch][b] = (int16_t)(sf[ch][b] - t[ch][b]);
}

static void dec_sns2(int16_t sf[2][32], int channels, int bands,
                     int16_t dradj[2][32]) {
    float t[2][32];
    for (int ch = 0; ch < channels; ch++)
        for (int b = 0; b < bands; b++) t[ch][b] = (float)sf[ch][b];
    for (int ch = 0; ch < channels; ch++) {
        for (int b = 0; b < bands; b++) {
            float v = t[ch][b];
            int left = (b == 0) ? (int)(t[ch][b] - 2.0f) : (int)t[ch][b - 1];
            int right = (b == bands - 1) ? (int)(t[ch][b] - 2.0f) : (int)t[ch][b + 1];
            double dl = (double)left - (double)v; if (dl < 0.0) dl = 0.0;
            double dr = (double)right - (double)v; if (dr < 0.0) dr = 0.0;
            t[ch][b] = (float)((double)v + 0.125 * dr + 0.175 * dl);
        }
        for (int b = 0; b < bands; b++)
            t[ch][b] = t[ch][b] + (float)b * 0.09677419066429138f;
    }
    for (int ch = 0; ch < channels; ch++) {
        float mx = -100.0f;
        for (int b = 0; b < bands; b++) {
            if (mx < t[ch][b]) mx = t[ch][b];
        }
        for (int b = 0; b < bands; b++)
            dradj[ch][b] = (int16_t)(int)(t[ch][b] - mx);
    }
}

static int dec_dem_term(int p) {
    if (p < 10) p = 10;
    int v = 4 * p - 40;
    return v < 40 ? v : 40;
}
static int dec_dem_weight(const int16_t *sf, const int16_t *bd, int b, int n) {
    int p = sf[b];
    int t = dec_dem_term(p);
    if (b == 0)
        return (bd[b] + 2) * (-6 * bd[b] + 4 * (p - sf[1]) + t + 4);
    if (b == n - 1)
        return (bd[b] + 2) * (-6 * bd[b] + 4 * (p + 1 - sf[n - 2]) + t);
    return (bd[b] + 2) * (-6 * bd[b] + 4 * (2 * p - sf[b - 1] - sf[b + 1]) + t);
}
static void dec_apply_frac(int16_t *sf, int16_t *qs, int16_t *psy,
                           const int16_t *edges, int bands, int frac, int low_br) {
    if (frac <= 0 || bands <= 1) return;
    int widths[32], active = 0;
    for (int b = 0; b < bands; b++) {
        widths[b] = edges[b + 1] - edges[b];
        if (qs[b] > 0) active += widths[b];
    }
    int budget = (active * frac) >> 3;
    if (!low_br) {
        for (int b = bands - 1; b >= 0 && budget >= 1; b--) {
            if (qs[b] > 0) {
                qs[b]--;
                psy[b]++;
                budget -= widths[b];
            }
        }
        return;
    }
    int w[32];
    for (int b = 0; b < bands; b++)
        w[b] = (qs[b] > 0) ? dec_dem_weight(sf, qs, b, bands) : 10000;
    while (budget >= 1) {
        int best = -1, bestw = 10000;
        for (int b = 0; b < bands; b++)
            if (qs[b] > 0 && w[b] <= bestw) { best = b; bestw = w[b]; }
        if (best < 0) break;
        qs[best]--;
        psy[best]++;
        budget -= widths[best];
        w[best] = (qs[best] > 0) ? dec_dem_weight(sf, qs, best, bands) : 10000;
    }
}


static int dec_check_fill(int16_t qsb, int sf_band, int sf_prev, int sf_next,
                          int width_p1, float *out) {
    float th;
    if (width_p1 < 3) th = 2.5f;
    else if (width_p1 < 5) th = 2.0f;
    else if (width_p1 < 9) th = 1.5f;
    else if (width_p1 < 17) th = 0.75f;
    else th = 0.25f;
    int mn = sf_prev < sf_next ? sf_prev : sf_next;
    int mx = sf_prev > sf_next ? sf_prev : sf_next;
    double d1 = (double)sf_band - 2.0;
    double d4 = (double)(mn + sf_band) * 0.5;
    if (!(d1 < d4)) d1 = d4;
    double d2 = (double)(2 * sf_band) - (double)(mx + sf_band) * 0.5;
    float s1 = (float)d1;
    float s3 = (float)d2;
    if (d2 > (double)s1) s1 = s1; else s1 = s3;
    float s0 = s1 - th;
    *out = s0;
    return (qsb < 1) && (s0 > 0.0f);
}

static void dec_fill_zero_bands(const int16_t *edges, int bands, int N,
                                int rate, const int16_t *sf, const int16_t *psy,
                                const int16_t *qs, int32_t *q, int16_t *sgn,
                                float *res) {
    if (bands < 1 || N < 1) return;
    uint32_t acc = 0;
    for (int b = 0; b < bands; b++) {
        int ed0 = edges[b], last = edges[b + 1] - 1;
        for (int k = ed0; k < last; k++) {
            int32_t qv = q[k];
            if (qv < 0) qv = -qv;
            acc += (uint32_t)qv * (uint32_t)k;
        }
    }
    uint32_t seed = acc & 0xffffu;
    int step = (rate / 2) / N;
    for (int b = 0; b < bands; b++) {
        int start = edges[b], last = edges[b + 1] - 1;
        int prev = (b > 0) ? b - 1 : 0;
        int next = (b + 1 < bands) ? b + 1 : bands - 1;
        float lvl = 0.0f;
        if (!dec_check_fill(qs[b], sf[b], sf[prev], sf[next],
                            last - start + 1, &lvl))
            continue;
        float amp = exp2f(lvl - (float)psy[b]);
        for (int k = start; k < last; k++) {
            seed = (seed * 31821u + 13849u) & 0xffffu;
            int sg = (seed <= 0x8000u) ? -1 : 1;
            res[k] = amp;
            sgn[k] = (int16_t)sg;
        }
    }
}
static int decode_subframe_spectra(L2hcDecoderState *st,
                                   const uint8_t *in, int in_bytes,
                                   int start_bit, int bit_limit,
                                   int rate, int N, int channels,
                                   int out_ch_base) {
    DecBitReader br = { in, bit_limit, ((in_bytes * 8 + 63) & ~63), start_bit };
    int low_br = (int)br_read(&br, 1);
    int ms_flag = 0;
    if (channels == 2) ms_flag = (int)br_read(&br, 1);
    int dr = (int)br_read(&br, 5);
    int global_gain = dr - 8;
    int frac = (int)br_read(&br, 3);
    int band_table_idx = (int)br_read(&br, 3);
    int bands = 32;
    if (low_br) bands = 16 + (int)br_read(&br, 4);
    int diff_flag = (int)br_read(&br, 1);

    int16_t sf[2][32], qs[2][32], psy[2][32];
    memset(sf, 0, sizeof(sf));
    memset(qs, 0, sizeof(qs));
    memset(psy, 0, sizeof(psy));

    int16_t edges[2][33];
    const int16_t *base = NULL;
    if (low_br) base = &BAND_480_LOW_BR[band_table_idx * 33];
    else if (N == 960) base = &BAND_960[band_table_idx * 33];
    else if (N == 480) base = &BAND_480[band_table_idx * 33];
    else if (N == 240) base = &BAND_240[band_table_idx * 33];
    else base = &BAND_120[band_table_idx * 33];
    for (int ch = 0; ch < channels; ch++)
        for (int b = 0; b <= 32; b++) edges[ch][b] = base[b];

    for (int ch = 0; ch < channels; ch++)
        unpack_sf_ch(&br, sf[ch], bands, diff_flag);

    int t4idx[2] = { 0, 0 }, t2idx[2] = { 0, 0 }, t1idx[2] = { 0, 0 };
    for (int ch = 0; ch < channels; ch++) {
        t4idx[ch] = (int)br_read(&br, 2);
        t2idx[ch] = (int)br_read(&br, 2);
        t1idx[ch] = (int)br_read(&br, 2);
    }

    int16_t dradj[2][32];
    memset(dradj, 0, sizeof(dradj));
    if (low_br) {
        if (channels == 2) dec_sns1(sf, channels, bands, ms_flag, dradj);
        else dec_sns2(sf, channels, bands, dradj);
    }
    for (int ch = 0; ch < channels; ch++) {
        for (int b = 0; b < bands; b++) {
            int v = sf[ch][b];
            int g = global_gain + dradj[ch][b];
            if (g < v) v = g;
            if (v < -8) v = -8;
            psy[ch][b] = (int16_t)v;
            int qsv = sf[ch][b] - v;
            if (qsv < 0) qsv = 0;
            qs[ch][b] = (int16_t)qsv;
        }
        dec_apply_frac(sf[ch], qs[ch], psy[ch], edges[ch], bands, frac, low_br);
    }

    int32_t (*q)[L2HC_DEC_MAX_N] = st->q + out_ch_base;
    int16_t (*sgn)[L2HC_DEC_MAX_N] = st->sgn + out_ch_base;
    float (*res)[L2HC_DEC_MAX_N] = st->res + out_ch_base;
    float (*spec)[L2HC_DEC_MAX_N] = st->spec + out_ch_base;
    for (int ch = 0; ch < channels; ch++) {
        memset(q[ch], 0, sizeof(q[ch][0]) * N);
        memset(sgn[ch], 0, sizeof(sgn[ch][0]) * N);
        memset(res[ch], 0, sizeof(res[ch][0]) * N);
        memset(spec[ch], 0, sizeof(spec[ch][0]) * N);
    }

    unpack_common_payload(&br, bit_limit, channels, N, bands, edges, qs, low_br,
                          t4idx, t2idx, t1idx, q, sgn);
    if (low_br || band_table_idx <= 4) {
        for (int ch = 0; ch < channels; ch++)
            dec_fill_zero_bands(edges[ch], bands, N, rate, sf[ch], psy[ch],
                                qs[ch], q[ch], sgn[ch], res[ch]);
    }
    unpack_residual(&br, bit_limit, channels, N, bands, edges, sf, qs,
                    q, sgn, res);

    for (int ch = 0; ch < channels; ch++) {
        const int16_t *ed = edges[ch];
        for (int b = 0; b < bands; b++) {
            float scale = ldexpf(1.0f, psy[ch][b]);
            int s = ed[b], e = ed[b + 1]; if (e > N) e = N;
            for (int k = s; k < e; k++) {
                float v = (float)q[ch][k] + res[ch][k];
                v = v * scale;
                v = v * (float)sgn[ch][k];
                spec[ch][k] = v;
            }
        }
    }
    if (channels == 2 && ms_flag) {
        for (int k = 0; k < N; k++) {
            float m = spec[0][k], s = spec[1][k];
            spec[0][k] = m + s;
            spec[1][k] = m - s;
        }
    }
    (void)in_bytes;
    return 0;
}

static int decode_frame(L2hcDecoderState *st, const uint8_t *in, int in_bytes,
                        uint8_t *out) {
    DecBitReader hbr = { in, in_bytes * 8, ((in_bytes * 8 + 63) & ~63), 0 };
    uint32_t h = br_read(&hbr, 7);
    int sr_idx = (int)((h >> 3) & 3);
    int ch_idx = (int)((h >> 2) & 1);
    int fl_idx = (int)(h & 3);
    static const int rates[4] = { 44100, 48000, 88200, 96000 };
    static const int ntab[4] = { 120, 240, 480, 960 };
    int rate = rates[sr_idx];
    int channels = ch_idx ? 2 : 1;
    int N = ntab[fl_idx];
    int fmt_ok = (N == 480 && rate <= 48000) || (N == 960 && rate >= 88200);

    /* GetParamByHeader -> SetParam updates the decoder context and raises
     * change flags before L2hcInitDecoder validates the new format. */
    uint16_t fl = st->reinit_flags;
    if (rate != st->sample_rate) {
        st->sample_rate = rate;
        st->cur_rate = rate;
        fl |= 0x2;
    }
    if (channels != st->channels) {
        st->channels = (int16_t)channels;
        st->cur_channels = (int16_t)channels;
        fl |= 0x8;
    }
    if (N != st->frame_samples) {
        st->frame_samples = (int16_t)N;
        st->cur_n = (int16_t)N;
        fl |= 0x20;
    }
    st->reinit_flags = fl;
    int reinit_flag = (fl & 0x2eu) != 0;
    float (*pcm)[2 * L2HC_DEC_MAX_N] =
        (float (*)[2 * L2HC_DEC_MAX_N])l2hc_dec_shared_pcm_get(&st->legacy_ctx);
    if (!pcm) return -1;
    if (reinit_flag) {
        /* L2hcInitDecoder clears the 3840-float state PCM delay line when
         * any format-affecting parameter changed, before validation. */
        memset(pcm, 0, 0xf00u * sizeof(float));
        if (!fmt_ok) return -34;
        st->reinit_flags = 0;
    } else {
        st->reinit_flags = 0;
    }
    /* Shared header / legacy-only state must follow format changes even on
     * algorithm-1 frames, because factory L2hcDecoder invokes
     * L2hcInitDecoder for every algorithm. InitOnlyDecoder runs whenever
     * InitDecCodecInfo accepted a frame with change flags, even if the
     * numeric format matches the previously accepted one. */
    l2hc_dec_shared_sync_format(&st->legacy_ctx, rate, channels, N, st->bits,
                                 reinit_flag);

    int algo = (int)((h >> 5) & 3u);
    if (algo != 1) {
        int rc = l2hc_dec_legacy_frame(&st->legacy_ctx, &g_l2hc_dec_pcm[0][0],
                                       rate, channels, N, st->bits, out, in,
                                       in_bytes, algo, st->mode);
        if (rc != 0) return rc;
        st->cur_rate = rate;
        st->cur_channels = (int16_t)channels;
        st->cur_n = (int16_t)N;
        return 0;
    }

    int total_bits = in_bytes * 8;
    int highcost = 0;
    if (rate >= 88200 && channels == 2) {
        double bitrate = ((double)rate * (double)total_bits) / 1000.0 / (double)N;
        if (bitrate > 299.0) highcost = 1;
    }

    if (highcost) {
        int payload = total_bits - 7;
        int first_len = payload / 2;
        decode_subframe_spectra(st, in, in_bytes, 7, 7 + first_len,
                                rate, N, 1, 0);
        decode_subframe_spectra(st, in, in_bytes, 7 + first_len, total_bits,
                                rate, N, 1, 1);
    } else {
        decode_subframe_spectra(st, in, in_bytes, 7, total_bits,
                                rate, N, channels, 0);
    }

    const float *tw = (N == 960) ? MDCT_TWIDDLE_960 : MDCT_TWIDDLE_480;
    const float *win = NULL;
    if (N == 960) win = MDCT_HRA_WINDOW_960_10MS;
    else if (N == 480) win = MDCT_HRA_WINDOW_480_10MS;
    else if (N == 240) win = MDCT_HRA_WINDOW_480_5MS;
    else win = MDCT_HRA_WINDOW_960_5MS;

    int carry_len = 4 * N;
    memcpy(&pcm[0][0], &g_l2hc_dec_pcm[0][0],
           (size_t)carry_len * sizeof(float));

    float sq2n = (float)sqrt((double)(2 * N));
    uint8_t *sh_temp = l2hc_dec_shared_temp_get(&st->legacy_ctx);
#define L2HC_DEC_WINDOW_CH(c) do { \
        hw_imdct_exact(st->imdct[c], st->spec[c], N, tw); \
        for (int i = 0; i < 2 * N; i++) st->imdct[c][i] *= sq2n; \
        if (sh_temp) memcpy(sh_temp, st->imdct[c], (size_t)(2 * N) * sizeof(float)); \
        for (int i = 0; i < N; i++) \
            pcm[c][i] = pcm[c][i] + st->imdct[c][i] * win[2 * N - 1 - i]; \
        for (int i = N; i < 2 * N; i++) \
            pcm[c][i] = st->imdct[c][i] * win[2 * N - 1 - i]; \
    } while (0)
    if (channels == 2) {
        /* Huawei DecodeMDCT channels output according to decoder mode:
         * mode 0 computes only channel 0 then copies it to channel 1;
         * mode 1 computes only channel 1 then copies it to channel 0;
         * mode 2 processes both channels normally. */
        if (st->mode == 0) {
            if (highcost) {
                /* Factory high-cost path seeds the first mono subframe
                 * from the persistent channel-1 delay line. */
                memcpy(pcm[0], &g_l2hc_dec_pcm[1][0],
                       (size_t)(2 * N) * sizeof(float));
            }
            L2HC_DEC_WINDOW_CH(0);
            memcpy(pcm[1], pcm[0], (size_t)(2 * N) * sizeof(float));
        } else if (st->mode == 1) {
            L2HC_DEC_WINDOW_CH(1);
            memcpy(pcm[0], pcm[1], (size_t)(2 * N) * sizeof(float));
        } else if (highcost) {
            /* Factory high-cost mode 2 decodes the second half first into
             * channel 1, then the first half into channel 0; the shared
             * scratch/temp therefore ends with channel 0's IMDCT. */
            L2HC_DEC_WINDOW_CH(1);
            L2HC_DEC_WINDOW_CH(0);
        } else {
            L2HC_DEC_WINDOW_CH(0);
            L2HC_DEC_WINDOW_CH(1);
        }
    } else {
        L2HC_DEC_WINDOW_CH(0);
    }
#undef L2HC_DEC_WINDOW_CH

    memcpy(&g_l2hc_dec_pcm[0][0], &pcm[0][0],
           (size_t)carry_len * sizeof(float));

    int out_off;
    if (N == 960) out_off = 360;
    else if (N == 480) out_off = (rate > 88199) ? 120 : 180;
    else if (N == 240) out_off = (rate > 88199) ? 0 : 60;
    else out_off = 0;
    int raw_bits = st->bits;
    int bps = raw_bits;
    if (bps < 0) bps = -bps;
    if (bps != 16 && bps != 24 && bps != 32) bps = 24;
    int bytes_per_sample = bps / 8;
    int stride = channels * bytes_per_sample;
    int32_t *tmp32 = (int32_t *)l2hc_dec_shared_temp_get(&st->legacy_ctx);
    if (raw_bits == -32) {
        for (int n = 0; n < N; n++) {
            for (int ch = 0; ch < channels; ch++) {
                float fs = pcm[ch][out_off + n];
                uint8_t *p = out + n * stride + ch * 4;
                if (fs != fs) {
                    uint32_t u = signbit(fs) ? 0xffc00000u : 0x7fc00000u;
                    memcpy(p, &u, 4);
                } else {
                    float v = fs / 8388607.0f;
                    if (v > 1.0f) v = 1.0f;
                    if (v < -1.0f) v = -1.0f;
                    memcpy(p, &v, 4);
                }
            }
        }
        for (int ch = 0; ch < channels; ch++) {
            for (int i = 0; i < N; i++) pcm[ch][i] = pcm[ch][N + i];
            for (int i = 0; i < N; i++)
                g_l2hc_dec_pcm[ch][i] = g_l2hc_dec_pcm[ch][N + i];
        }
        st->cur_rate = rate;
        st->cur_channels = (int16_t)channels;
        st->cur_n = (int16_t)N;
        return 0;
    }
    if (bps == 16) {
        const double scale = 1.0 / 256.0, maxv = 32767.0;
        for (int n = 0; n < N; n++) {
            for (int ch = 0; ch < channels; ch++) {
                float fs = pcm[ch][out_off + n];
                double d = (double)fs * scale;
                int64_t iv;
                if (fs != fs) iv = -(int64_t)maxv;
                else if (fs > 0.0f) { d += 0.5; if (!(d < maxv)) d = maxv; iv = (int64_t)d; }
                else { d -= 0.5; if (!(d > -maxv)) d = -maxv; iv = (int64_t)d; }
                uint8_t *p = out + n * stride + ch * 2;
                int16_t s16 = (int16_t)iv;
                p[0] = (uint8_t)(s16 & 0xff);
                p[1] = (uint8_t)((s16 >> 8) & 0xff);
            }
        }
    } else if (bps == 24) {
        const double scale = 1.0, maxv = 8388607.0;
        for (int n = 0; n < N; n++) {
            for (int ch = 0; ch < channels; ch++) {
                float fs = pcm[ch][out_off + n];
                double d = (double)fs * scale;
                int64_t iv;
                if (fs != fs) iv = -(int64_t)maxv;
                else if (fs > 0.0f) { d += 0.5; if (!(d < maxv)) d = maxv; iv = (int64_t)d; }
                else { d -= 0.5; if (!(d > -maxv)) d = -maxv; iv = (int64_t)d; }
                if (tmp32) tmp32[n * channels + ch] = (int32_t)iv;
                uint8_t *p = out + n * stride + ch * 3;
                uint32_t u = (uint32_t)(int32_t)iv;
                p[0] = (uint8_t)(u & 0xff);
                p[1] = (uint8_t)((u >> 8) & 0xff);
                p[2] = (uint8_t)((u >> 16) & 0xff);
            }
        }
    } else {
        const double scale = 256.0, maxv = 2147483647.0;
        for (int n = 0; n < N; n++) {
            for (int ch = 0; ch < channels; ch++) {
                float fs = pcm[ch][out_off + n];
                double d = (double)fs * scale;
                int64_t iv;
                if (fs != fs) iv = -(int64_t)maxv;
                else if (fs > 0.0f) { d += 0.5; if (!(d < maxv)) d = maxv; iv = (int64_t)d; }
                else { d -= 0.5; if (!(d > -maxv)) d = -maxv; iv = (int64_t)d; }
                uint8_t *p = out + n * stride + ch * 4;
                int32_t s32 = (int32_t)iv;
                p[0] = (uint8_t)(s32 & 0xff);
                p[1] = (uint8_t)((s32 >> 8) & 0xff);
                p[2] = (uint8_t)((s32 >> 16) & 0xff);
                p[3] = (uint8_t)((s32 >> 24) & 0xff);
            }
        }
    }
    for (int ch = 0; ch < channels; ch++) {
        for (int i = 0; i < N; i++) pcm[ch][i] = pcm[ch][N + i];
        for (int i = 0; i < N; i++)
            g_l2hc_dec_pcm[ch][i] = g_l2hc_dec_pcm[ch][N + i];
    }

    st->cur_rate = rate;
    st->cur_channels = (int16_t)channels;
    st->cur_n = (int16_t)N;
    return 0;
}
int AudioL2hcDecGetSize(int32_t *out_size) {
    if (!out_size) return -1;
    if (((uintptr_t)out_size & 3u) != 0) return -2;
    *out_size = 0x10318;
    return 0;
}

int AudioL2hcDecInit(void **state_out, void *buf, int32_t size) {
    if (!state_out) return -3;
    if (((uintptr_t)state_out & 3u) != 0) return -5;
    if (!buf) return -4;
    if ((uint32_t)size < 0x10318u) return -6;
    if (sizeof(L2hcDecoderState) + 7u > 0x10318u) return -6;
    uintptr_t aligned = ((uintptr_t)buf + 7u) & ~(uintptr_t)7u;
    L2hcDecoderState *st = (L2hcDecoderState *)aligned;
    memset(st, 0, sizeof(*st));
    st->magic = L2HC_DEC_STATE_MAGIC;
    st->guard = L2HC_DEC_STATE_GUARD;
    st->sample_rate = 96000;
    st->bits = 24;
    st->channels = 2;
    st->frame_samples = 960;
    st->mode = 2;
    st->cur_rate = 96000;
    st->cur_bits = 24;
    st->cur_channels = 2;
    st->cur_n = 960;
    st->cur_mode = 2;
    *state_out = st;
    return 0;
}

typedef struct {
    int32_t sample_rate;
    int16_t bits;
    int16_t channels;
    int16_t frame_samples;
    int16_t mode;
} L2hcDecParam;

typedef struct {
    const uint8_t *in_ptr;
    uint32_t in_bytes;
    uint32_t reserved;
    uint8_t *out_ptr;
    uint32_t out_bytes;
} L2hcDecIo;

int AudioL2hcDecSetParam(void *state, const L2hcDecParam *param) {
    if (!state) return -7;
    if (((uintptr_t)state & 7u) != 0) return -8;
    L2hcDecoderState *st = (L2hcDecoderState *)state;
    if (st->magic != L2HC_DEC_STATE_MAGIC) return -11;
    if (st->guard != L2HC_DEC_STATE_GUARD) return -12;
    if (!param) return -9;
    if (((uintptr_t)param & 7u) != 0) return -10;
    int bits = (int)param->bits;
    if (bits != 16 && bits != 24 && bits != 32 && bits != -32) return -13;
    if (bits != (int)st->bits) st->reinit_flags |= 0x4;
    st->bits = (int16_t)bits;
    st->cur_bits = (int16_t)bits;
    unsigned mode = (unsigned)(uint16_t)param->mode;
    if (mode >= 3u) {
        st->mode = 2;
        st->cur_mode = 2;
        return -38;
    }
    st->mode = (int16_t)mode;
    st->cur_mode = (int16_t)mode;
    return 0;
}

int AudioL2hcDecApply(void *state, L2hcDecIo *io) {
    if (!state) return -20;
    if (((uintptr_t)state & 7u) != 0) return -21;
    L2hcDecoderState *st = (L2hcDecoderState *)state;
    if (st->magic != L2HC_DEC_STATE_MAGIC) return -22;
    if (st->guard != L2HC_DEC_STATE_GUARD) return -23;
    if (!io) return -24;
    if (((uintptr_t)io & 7u) != 0) return -25;
    if (!io->out_ptr) return -29;
    if (((uintptr_t)io->out_ptr & 7u) != 0) return -30;
    if (io->in_bytes < 1u || io->in_bytes > 0x560u) return -28;
    if (!io->in_ptr) return -26;
    if (((uintptr_t)io->in_ptr & 7u) != 0) return -27;
    int rc = decode_frame(st, io->in_ptr, (int)io->in_bytes, io->out_ptr);
    if (rc != 0) return rc;
    int bits = st->bits;
    if (bits < 0) bits = -bits;
    io->out_bytes = (uint32_t)st->cur_n * (uint32_t)st->cur_channels *
                    (uint32_t)(bits >> 3);
    return 0;
}

int AudioL2hcDecGetParam(void *state, L2hcDecParam *out) {
    if (!state) return -14;
    if (((uintptr_t)state & 7u) != 0) return -15;
    L2hcDecoderState *st = (L2hcDecoderState *)state;
    if (st->magic != L2HC_DEC_STATE_MAGIC) return -18;
    if (st->guard != L2HC_DEC_STATE_GUARD) return -19;
    if (!out) return -16;
    if (((uintptr_t)out & 7u) != 0) return -17;
    out->sample_rate = st->cur_rate;
    out->bits = st->cur_bits;
    out->channels = st->cur_channels;
    out->frame_samples = st->cur_n;
    out->mode = st->cur_mode;
    return 0;
}
int AudioL2hcDecGetVersion(void *out) {
    if (!out) return -36;
    if (((uintptr_t)out & 3u) != 0) return -37;
    memcpy(out, l2hc_version_block, sizeof(l2hc_version_block));
    return 0;
}
#if defined(L2HC_DECODER_HOST_TEST) && !defined(L2HC_DECODER_NO_MAIN)
#include <stdio.h>
int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: dec <bits> <out.pcm> <bps> <max_frames> [frame_bytes]\n");
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 3;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(sz);
    if (fread(buf, 1, sz, f) != (size_t)sz) return 4;
    fclose(f);
    int bps = atoi(argv[3]);
    int max_frames = atoi(argv[4]);
    int32_t stsize = 0;
    AudioL2hcDecGetSize(&stsize);
    void *mem = malloc(stsize + 16);
    void *st = NULL;
    AudioL2hcDecInit(&st, mem, stsize);
    int hdr_ch = (buf[0] >> 3) & 1;
    _Alignas(8) L2hcDecParam p = { 96000, (int16_t)bps, 2, 960, (int16_t)(hdr_ch ? 2 : 1) };
    if (AudioL2hcDecSetParam(st, &p) != 0) return 5;
    FILE *o = fopen(argv[2], "wb");
    int frame_bytes = (argc >= 6) ? atoi(argv[5]) : 400;
    int frames = (int)(sz / frame_bytes);
    if (max_frames > 0 && frames > max_frames) frames = max_frames;
    static uint8_t out[8192];
    static uint64_t inbuf[0x600 / 8 + 1];
    for (int i = 0; i < frames; i++) {
        memcpy(inbuf, buf + i * frame_bytes, (size_t)frame_bytes);
        L2hcDecIo io;
        io.in_ptr = (const uint8_t *)inbuf;
        io.in_bytes = frame_bytes;
        io.reserved = 0;
        io.out_ptr = out;
        io.out_bytes = 0;
        int r = AudioL2hcDecApply(st, &io);
        L2hcDecParam q;
        AudioL2hcDecGetParam(st, &q);
        fprintf(stderr, "frame %d ret=%d rate=%d bits=%d ch=%d N=%d mode=%d\n",
                i, r, q.sample_rate, q.bits, q.channels, q.frame_samples, q.mode);
        if (r != 0) break;
        fwrite(out, 1, io.out_bytes, o);
    }
    fclose(o);
    return 0;
}
#endif