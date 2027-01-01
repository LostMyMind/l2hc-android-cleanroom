/*
 * L2HC decoder frame bridge: header initialization, bitstream packing and
 * legacy algorithm dispatch (algorithms 0/2/3).
 *
 * Developed by 极昼D.
 * SPDX-License-Identifier: MIT
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

extern const unsigned char l2hc_ro_data_8f00[0x5198];
extern float g_l2hc_dec_pcm[2][1920];

extern void L2hcBitsToIndex(void *only_state, void *header, void *lvec, void *reader);
extern void L2hcInitOnlyDecoder(long header, long only_state);
extern void L2hcInitDecRequiredState(long header, long only_state);
extern void L2hcOnlyDecoder(long only_state, long header, long temp);
extern void L2hcOnlyDecToPCM(long header, long pcm, long temp);
extern void MixTimeFre(long state, uint32_t flag);

typedef struct {
    unsigned char *mem;
    int inited;
    int rate, ch, N, bits;
} LegacyCtx;

static int calc_out_off(int rate, int N) {
    if (N == 960) return 360;
    if (N == 480) return (rate > 88199) ? 120 : 180;
    if (N == 240) return (rate > 88199) ? 0 : 60;
    return 0;
}
static const void *calc_win(int rate, int N) {
    uintptr_t o;
    if (N == 120) o = 0x91d8;
    else if (N == 240) o = (rate > 88199) ? 0x9598 : 0x9d18;
    else if (N == 480) o = (rate > 88199) ? 0xa498 : 0xb398;
    else o = 0xc298;
    return (const void *)(l2hc_ro_data_8f00 + (o - 0x8f00));
}


static void unpack_mono_hdr(unsigned char *only, unsigned char *hdr, uint64_t *lvec, uint32_t *r)
{
    int32_t bits = *(int32_t *)(hdr + 0xec);
    int32_t half = (bits < 0 ? bits + 1 : bits) >> 1;
    uint16_t mode = *(uint16_t *)(hdr + 0x102);
    if (mode == 1) {
        *(int32_t *)(hdr + 0xec) = bits - half;
        int32_t q = (bits < 0 ? bits + 0x7f : bits) >> 7;
        int32_t rem = half % 0x40;
        int32_t n1 = (int32_t)r[1] + q;
        int32_t n0 = (int32_t)r[0] - rem;
        if (rem <= (int32_t)r[0]) { r[0] = (uint32_t)n0; r[1] = (uint32_t)n1; }
        else { r[0] = (uint32_t)(n0 + 0x40); r[1] = (uint32_t)(n1 + 1); }
    } else if (mode == 0) {
        *(int32_t *)(hdr + 0xec) = half;
    }
    L2hcBitsToIndex((void *)only, hdr, lvec, r);
    (void)lvec; (void)r;
}

static void run_tf(long m, unsigned char *hdr, unsigned char *only,
                   unsigned char *pcm, unsigned char *temp, int algo)
{
    if (algo == 0) {
        L2hcOnlyDecoder((long)only, (long)hdr, (long)temp);
        L2hcOnlyDecToPCM((long)hdr, (long)pcm, (long)temp);
    } else {
        if (algo == 3) L2hcInitDecRequiredState((long)hdr, (long)only);
        L2hcOnlyDecoder((long)only, (long)hdr, (long)temp);
        MixTimeFre(m, (algo == 2) ? 1u : 0u);
    }
}

static LegacyCtx *legacy_ensure(void **ctx_slot)
{
    LegacyCtx *c = (LegacyCtx *)*ctx_slot;
    if (!c) {
        c = (LegacyCtx *)calloc(1, sizeof(LegacyCtx));
        if (!c) return NULL;
        c->mem = (unsigned char *)calloc(1, 0x10318);
        if (!c->mem) { free(c); return NULL; }
        /* Factory AudioL2hcDecInit -> L2hcInitDecoder runs once with the
           default 2-channel state before any frame param override; mono
           streams keep the 1e-11 init values in channel 1 arrays. */
        unsigned char *m0 = c->mem;
        *(uint16_t *)(m0 + 0x18 + 4) = 2;
        L2hcInitOnlyDecoder((long)(m0 + 0x18), (long)(m0 + 0x140));
        *ctx_slot = c;
    }
    return c;
}

/* Huawei keeps a single state block for all algorithms: the legacy decoder
 * state (0x140), the MDCT state (0x4770), the PCM delay lines (0xa3a4),
 * the shared scratch/temp buffer (0xe50c), and the per-frame header (0x18).
 * The clean-room split keeps the MDCT arrays in L2hcDecoderState, so expose
 * the factory-layout PCM/temp buffers and header initialization so that
 * frames switching between algorithm 1 and legacy algorithms share exactly
 * the same persistent state. */
float *l2hc_dec_shared_pcm_get(void **ctx_slot)
{
    LegacyCtx *c = legacy_ensure(ctx_slot);
    return c ? (float *)(c->mem + 0xa3a4) : NULL;
}

uint8_t *l2hc_dec_shared_temp_get(void **ctx_slot)
{
    LegacyCtx *c = legacy_ensure(ctx_slot);
    return c ? (c->mem + 0xe50c) : NULL;
}

void l2hc_dec_shared_sync_format(void **ctx_slot, int rate, int ch, int N,
                                 int bits, int force)
{
    LegacyCtx *c = legacy_ensure(ctx_slot);
    if (!c) return;
    unsigned char *m = c->mem;
    unsigned char *h = m + 0x18;
    unsigned char *only = m + 0x140;
    if (!force && c->inited && c->rate == rate && c->ch == ch &&
        c->N == N && c->bits == bits)
        return;
    /* L2hcInitDecoder: on format change initialize the shared header and
     * legacy-only state. PCM clearing is done by decode_frame (common to all
     * algorithms) only when the format-affecting change flags are set. */
    *(int *)(h + 0) = rate;
    *(uint16_t *)(h + 4) = (uint16_t)ch;
    *(uint16_t *)(h + 6) = (uint16_t)bits;
    *(uint16_t *)(h + 8) = (uint16_t)N;
    int low = (rate < 88200);
    *(uint16_t *)(h + 0xa) = (uint16_t)(low ? (N / 0x78) : (N / 0xf0));
    *(uint16_t *)(h + 0xe) = (uint16_t)(low ? (N * 2) : N);
    *(uint16_t *)(h + 0x10) = (uint16_t)(low ? N : (N / 2));
    *(uint16_t *)(h + 0x12) = (uint16_t)(low ? (N / 2) : (N / 4));
    *(float *)(h + 0xf8) = (float)(((double)N * 1000.0) / (double)rate);
    *(uint32_t *)(h + 0xfc) = 0;
    *(uintptr_t *)(h + 0xe0) = (uintptr_t)calc_win(rate, N);
    *(uint16_t *)(h + 0xe8) = (uint16_t)calc_out_off(rate, N);
    L2hcInitOnlyDecoder((long)h, (long)only);
    c->inited = 1;
    c->rate = rate; c->ch = ch; c->N = N; c->bits = bits;
}

int l2hc_dec_legacy_frame(void **ctx_slot, float *global_pcm, int rate, int ch,
                          int N, int bits, uint8_t *out, const uint8_t *in,
                          int in_bytes, int algo, int mode)
{
    LegacyCtx *c = legacy_ensure(ctx_slot);
    if (!c) return -1;
    unsigned char *m = c->mem;
    unsigned char *h = m + 0x18;          /* factory header / param layout */
    unsigned char *only = m + 0x140;
    unsigned char *pcm = m + 0xa3a4;
    unsigned char *temp = m + 0xe50c;

    /* L2hcDecoder increments the frame counter before header detection. */
    (*(uint32_t *)(h + 0xfc))++;
    int reinit = (!c->inited || c->rate != rate || c->ch != ch ||
                  c->N != N || c->bits != bits);
    if (reinit) {
        memset(pcm, 0, 0xf00 * sizeof(float)); /* L2hcInitFvec(0,state+0xa3a4,0xf00) */
        *(int *)(h + 0) = rate;
        *(uint16_t *)(h + 4) = (uint16_t)ch;
        *(uint16_t *)(h + 6) = (uint16_t)bits;
        *(uint16_t *)(h + 8) = (uint16_t)N;
        int low = (rate < 88200);
        *(uint16_t *)(h + 0xa) = (uint16_t)(low ? (N / 0x78) : (N / 0xf0));
        *(uint16_t *)(h + 0xe) = (uint16_t)(low ? (N * 2) : N);
        *(uint16_t *)(h + 0x10) = (uint16_t)(low ? N : (N / 2));
        *(uint16_t *)(h + 0x12) = (uint16_t)(low ? (N / 2) : (N / 4));
        *(float *)(h + 0xf8) = (float)(((double)N * 1000.0) / (double)rate);
        *(uint32_t *)(h + 0xfc) = 0;
        *(uintptr_t *)(h + 0xe0) = (uintptr_t)calc_win(rate, N);
        *(uint16_t *)(h + 0xe8) = (uint16_t)calc_out_off(rate, N);
        L2hcInitOnlyDecoder((long)h, (long)only); c->inited = 1;
        c->rate = rate; c->ch = ch; c->N = N; c->bits = bits;
    }
    *(uint16_t *)(m + 0x11a) = (uint16_t)mode;
    *(uint16_t *)(h + 0x18) = (uint16_t)algo;
    *(uint32_t *)(h + 0xec) = (uint32_t)(in_bytes * 8 - 7);

    /* L2hcDecoder: lvec 0x568 bytes, init zero + BytesToWords. */
    uint64_t lvec[173];
    memset(lvec, 0, sizeof(lvec));
    int nw = (in_bytes + 7) / 8;
    if (nw > 172) nw = 172;
    for (int i = 0; i < nw; i++) {
        uint64_t v = 0;
        const uint8_t *p = in + (size_t)i * 8;
        for (int b = 0; b < 8; b++) v = (v << 8) | p[b];
        lvec[i] = v;
    }
    uint32_t reader[2] = { 57u, 0u };
    double brate = (((double)(in_bytes * 8 - 7 + 7) / 1000.0) * (double)rate) / (double)N;
    int highcost = (rate >= 88200 && ch == 2 && (float)brate > 299.0f);
    if (!highcost) {
        L2hcBitsToIndex(only, h, lvec, reader); memcpy(pcm, global_pcm, (size_t)4 * N * sizeof(float));
        run_tf((long)m, h, only, pcm, temp, algo); memcpy(global_pcm, pcm, (size_t)4 * N * sizeof(float)); } else {
        unsigned char hc[0x108];
        memcpy(hc, h, sizeof(hc));
        uint16_t uVar5 = *(uint16_t *)(hc + 8);
        *(uint16_t *)(hc + 4) = 1;
        if (*(uint16_t *)(m + 0x11a) == 2) *(uint16_t *)(hc + 0x102) = 1;
        uint32_t r1[2] = { 57u, 0u };
        unpack_mono_hdr(only, hc, lvec, r1);
        memcpy(pcm, global_pcm + 1920, (size_t)(uVar5 << 1) * sizeof(float));
        run_tf((long)m, hc, only, pcm, temp, algo); memcpy(global_pcm + 1920, pcm, (size_t)(uVar5 << 1) * sizeof(float));
        uint32_t uVar12 = (uint32_t)N << 1;
        for (uint32_t i = 0; i < (uVar12 & 0xfffe); i++) {
            ((float *)pcm)[i + 0x780] = ((float *)pcm)[i];
        }
        if (*(uint16_t *)(m + 0x11a) == 2) {
            *(uint32_t *)(hc + 0xec) = *(uint32_t *)(m + 0x104);
            *(uint16_t *)(hc + 0x102) = 0;
            uint32_t r2[2] = { 57u, 0u };
            uVar12 = (uint32_t)uVar5 << 1;
            unpack_mono_hdr(only, hc, lvec, r2);
            memcpy(pcm, global_pcm, (size_t)uVar12 * sizeof(float));
            run_tf((long)m, hc, only, pcm, temp, algo); }
        memcpy(global_pcm, pcm, (size_t)uVar12 * sizeof(float)); }


    int raw_bits = bits;
    int bps = raw_bits;
    if (bps < 0) bps = -bps;
    if (bps != 16 && bps != 24 && bps != 32) bps = 24;
    int bytes_per_sample = bps / 8;
    int stride = ch * bytes_per_sample;
    int off = *(uint16_t *)(m + 0x100);
    int32_t *tmp32 = (int32_t *)temp;
    if (raw_bits == -32) {
        for (int n = 0; n < N; n++) {
            for (int cc = 0; cc < ch; cc++) {
                float fs = *(float *)(pcm + (size_t)cc * 0x1e00 + (size_t)(off + n) * 4);
                uint8_t *p = out + (size_t)n * stride + (size_t)cc * 4;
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
        for (int cc = 0; cc < ch; cc++) {
            memmove(pcm + (size_t)cc * 0x1e00, pcm + (size_t)cc * 0x1e00 + (size_t)N * 4,
                    (size_t)N * 4);
            memmove((unsigned char *)(global_pcm + (size_t)cc * 1920),
                    (unsigned char *)(global_pcm + (size_t)cc * 1920) + (size_t)N * 4,
                    (size_t)N * 4);
        }
        return 0;
    }
    for (int n = 0; n < N; n++) {
        for (int cc = 0; cc < ch; cc++) {
            float fs = *(float *)(pcm + (size_t)cc * 0x1e00 + (size_t)(off + n) * 4);
            double scale, maxv;
            if (bps == 16) { scale = 1.0 / 256.0; maxv = 32767.0; }
            else if (bps == 24) { scale = 1.0; maxv = 8388607.0; }
            else { scale = 256.0; maxv = 2147483647.0; }
            double d = (double)fs * scale;
            int64_t iv;
            if (fs != fs) {
                /* hw: fcmp/NAN takes the <=0 branch, fmaxnm(NaN,-max) -> -max */
                iv = -(int64_t)maxv;
            } else if (fs > 0.0f) {
                d += 0.5;
                if (!(d < maxv)) d = maxv;   /* fminnm */
                iv = (int64_t)d;
            } else {
                d -= 0.5;
                if (!(d > -maxv)) d = -maxv; /* fmaxnm */
                iv = (int64_t)d;
            }
            if (bps == 24) tmp32[(size_t)n * ch + cc] = (int32_t)iv;
            uint8_t *p = out + (size_t)n * stride + (size_t)cc * bytes_per_sample;
            if (bps == 16) {
                int16_t s16 = (int16_t)iv;
                p[0] = (uint8_t)(s16 & 0xff);
                p[1] = (uint8_t)((s16 >> 8) & 0xff);
            } else if (bps == 24) {
                uint32_t u = (uint32_t)(int32_t)iv;
                p[0] = (uint8_t)(u & 0xff);
                p[1] = (uint8_t)((u >> 8) & 0xff);
                p[2] = (uint8_t)((u >> 16) & 0xff);
            } else {
                int32_t s32 = (int32_t)iv;
                p[0] = (uint8_t)(s32 & 0xff);
                p[1] = (uint8_t)((s32 >> 8) & 0xff);
                p[2] = (uint8_t)((s32 >> 16) & 0xff);
                p[3] = (uint8_t)((s32 >> 24) & 0xff);
            }
        }
    }
    for (int cc = 0; cc < ch; cc++) {
        memmove(pcm + (size_t)cc * 0x1e00, pcm + (size_t)cc * 0x1e00 + (size_t)N * 4,
                (size_t)N * 4);
        memmove((unsigned char *)(global_pcm + (size_t)cc * 1920),
                (unsigned char *)(global_pcm + (size_t)cc * 1920) + (size_t)N * 4,
                (size_t)N * 4);
    }
    return 0;
}


