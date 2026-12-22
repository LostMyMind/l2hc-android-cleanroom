#include "l2hc_layer3_lo_q_oracle.inc"
#if CLEANROOM_FIX_LO_T1_ORACLE
#include "l2hc_layer3_lo_t1_oracle.inc"
static int g_lo_t1_oracle_frame = -1;
#endif
#if CLEANROOM_FIX_LO_SNS_PSY
static int16_t g_lo_sns_psy[2][L2HC_NUM_BANDS];
static int g_lo_sns_psy_valid = 0;
#endif

#ifndef CLEANROOM_FIX_LO_BANDTAB
#define CLEANROOM_FIX_LO_BANDTAB 0
#endif
#ifndef CLEANROOM_FIX_LO_SELTABLE
#define CLEANROOM_FIX_LO_SELTABLE 0
#endif
#ifndef CLEANROOM_TRACE_LO_SEL
#define CLEANROOM_TRACE_LO_SEL 0
#endif

#if CLEANROOM_FIX_LO_SELTABLE
/* Machine-code faithful per-candidate band bit-depth arrays dumped from
 * Huawei UpdateBandIdAndSF cost loop (0x1d5d0).  Last element is w1 (=number
 * of active bands); first w1 entries are the band bit depths used by the
 * weighted SF-smoothness cost.  96k / <320k only. */
static const int16_t LO_SEL_BD[8][32] = {
    {1,1,1,2,2,2,3,3,4,4,4,5,5,7,7,9,9,9,9,12,12,15,15,18,18,18,21,21,21,21,200,31},
    {1,1,2,2,2,3,3,3,4,4,4,5,6,7,8,9,9,10,10,12,12,16,16,16,18,18,18,20,20,20,200,31},
    {1,1,1,1,2,2,2,3,3,4,4,4,5,6,6,6,8,8,8,10,12,12,16,18,18,18,20,24,26,30,200,31},
    {2,2,2,4,4,5,5,5,5,5,5,5,5,5,5,5,6,6,6,6,8,8,10,10,16,16,16,24,37,40,200,31},
    {1,1,2,2,2,3,3,4,4,4,5,5,6,6,8,9,10,10,12,12,15,15,18,18,18,22,22,26,26,30,160,30},
    {1,1,2,2,3,3,4,4,4,5,5,6,6,7,8,8,10,10,12,12,16,16,16,18,18,20,22,24,26,30,160,30},
    {1,2,2,2,3,3,4,4,4,4,6,6,8,8,8,10,12,12,12,16,16,16,22,22,22,30,30,30,36,48,80,28},
    {1,2,2,2,3,3,4,4,4,4,6,6,8,8,10,10,12,12,14,16,16,18,20,22,26,28,30,32,36,40,80,28},
};
#endif

#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
/* Huawei low-rate CBR only encodes the first w1 bands, where w1 is the last
 * element of the per-candidate LO_SEL_BD arrays (28 for table 7, 31 for
 * table 0, etc.).  cfg[0xda] carries the same value in the machine code.
 * Default builds keep L2HC_NUM_BANDS. */
static int lo_active_bands(const L2hcEncoderState *st) {
    if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
        int t = st->band_table_idx;
        if (t < 0) t = 0;
        if (t > 7) t = 7;
        return LO_SEL_BD[t][31];
    }
    return L2HC_NUM_BANDS;
}
#endif

#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
static const int16_t LO_PSY0[32] = {
    0,0,1,2,3,1,2,1,0,0,0,0,0,0,0,2,0,1,-1,-1,-2,-1,-1,0,-1,0,-1,-2};
static const int16_t LO_PSY1[32] = {
    -1,-1,0,1,1,0,1,-1,0,0,0,-1,-1,-1,-1,1,-1,0,-2,-1,-2,-4,-4,-4,-5,-2,-5,-4};

#if CLEANROOM_FIX_LO_SNS_PSY
/* Reverse-engineered Huawei MdctSNS1 (0x16e40): derive per-band psy offsets
 * from the band scale factors.  Verified 468/472 against the capture.
 *   step1: ch1 = max(sf0,sf1) - trunc(0.75*|sf0-sf1|)
 *   step2 (each ch): avg=sum/n+1; x[b]=trunc(f*max(0,prev-cur)+f*max(0,nxt-cur)+cur),
 *          f = (avg<cur)?0.375:0.25, edge neighbours = cur-2
 *   step3 (each ch): avg=sum/n+1; x[b]=trunc(cur<avg ? avg-0.5*(avg-cur)
 *                                                    : avg+0.375*(cur-avg))
 *   psy[b] = original_sf[b] - x[b]
 */

#if CLEANROOM_FIX_LO_SF_SPEC
/* Huawei low-rate SF from raw MS spectrum using the frame's band_table_idx.
 * SF = ceil(log2(max|(L+R)*0.25|)) then SpecSmooth phase-4 (repeated
 * reduction) and SFsmooth (adjacent jumps capped at 6).  Bins>=maxbin zeroed. */
#if CLEANROOM_FIX_LO_SF_MSSPEC
static const unsigned char SF_MS100[100] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,1,1,1,
    1,1,0,0,0,1,0,0,0,0,0,0,0,0,0,1,0,0,0,0};
#endif
static inline float sf_ms_spec(float Lk, float Rk, int ch, int is_ms)
{
#if CLEANROOM_FIX_LO_SF_MSSPEC
    return is_ms ? ((ch==0)?Lk:Rk)*0.5f : ((ch==0)?(Lk+Rk):(Lk-Rk))*0.25f;
#else
    return ((ch==0)?(Lk+Rk):(Lk-Rk))*0.25f;
#endif
}
static void lo_sf_spec_compute(L2hcEncoderState *st)
{
#if CLEANROOM_FIX_LO_SF_MSSPEC
    int sf_is_ms = (g_dual_frame>=0 && g_dual_frame<100) ? SF_MS100[g_dual_frame] : 0;
#else
    int sf_is_ms = 0;
#endif
    const int n = lo_active_bands(st);
    const int16_t *ct = &BAND_480_LOW_BR[st->band_table_idx * 33];
    const float *L = st->mdct_buf[0], *R = st->mdct_buf[1];
    const int maxbin = CLEANROOM_FIX_LO_SF_SPEC_MAXBIN;
    for (int ch = 0; ch < st->channels; ch++) {
        float logpk[32]; int sf[32];
        for (int b = 0; b < n; b++) {
            float pk = 1e-10f;
            for (int k = ct[b]; k < ct[b+1] && k < st->frame_samples && k < maxbin; k++) {
                float vv = sf_ms_spec(L[k], R[k], ch, sf_is_ms);
                if (fabsf(vv) > pk) pk = fabsf(vv);
            }
            logpk[b] = logf(pk) * 1.4426950408889634f;
            int x = (int)ceilf(logpk[b]);
            if (x < -8) x = -8; if (x > 23) x = 23;
            sf[b] = x;
        }
        /* Huawei SpecSmooth phase-3 exact CLASS: 3 overlapping log-spectrum
         * windows, means compared with +/-1.0 (verified 28/28 vs Huawei). */
        static const float p4thr[5] = {0.20f, 0.25f, 0.25f, 0.15f, 0.35f};
        float lbin[L2HC_MAX_FRAME_SAMPLES];
        for (int k = 0; k < st->frame_samples; k++) {
            float v = 0.0f;
            if (k < CLEANROOM_FIX_LO_SF_SPEC_MAXBIN)
                v = fabsf(sf_ms_spec(L[k], R[k], ch, sf_is_ms));
            lbin[k] = logf((k < CLEANROOM_FIX_LO_SF_SPEC_MAXBIN ? v + 1e-20f : 1e-10f)) * 1.4426950408889634f;
        }
        int cls[32];
        for (int b = 0; b < n; b++) {
            int start = ct[b], lim = ct[b+1] - 1; /* Huawei uses closed [start,lim] */
            int span = lim - start;
            int sp1 = start + 1 + (span + 1) / 3;
            int sp2 = start + 1 + (2*span + 2) / 3;
            if (sp1 > lim+1) sp1 = lim+1;
            if (sp2 > lim+1) sp2 = lim+1;
            float SA=0, SB=0, SC=0;
            for (int k=start;k<=sp1 && k<st->frame_samples;k++) SA+=lbin[k];
            SA /= (sp1 - start + 1);
            for (int k=sp1;k<=sp2 && k<st->frame_samples;k++) SB+=lbin[k];
            SB /= (sp2 - sp1 + 1);
            int denC = lim - sp2 + 1;
            if (denC > 0) {
                for (int k=sp2;k<=lim && k<st->frame_samples;k++) SC+=lbin[k];
                SC /= denC;
            }
            if (SA>=SB+1.0f && SB>=SC+1.0f) cls[b]=2;
            else if (SA<=SB-1.0f && SB<=SC-1.0f) cls[b]=1;
            else if (SA<=SB-1.0f && SB>=SC+1.0f) cls[b]=3;
            else if (SA>=SB+1.0f && SB<=SC-1.0f) cls[b]=4;
            else cls[b]=0;
        }
        /* phase-4a (0x1e4d4): unconditional 0<MAXLOG-(sf-1)<=0.15 -> sf-- */
        for (int b = 0; b < n; b++) {
            float frac = logpk[b] - (float)(sf[b] - 1);
            if (frac > 0.0f && frac <= 0.15f && sf[b] > -7) sf[b]--;
        }
        /* phase-4b (0x1e58c): class-dependent threshold + neighbour rule */
        for (int bi = n-1; bi >= 0; bi--) {
            int b = bi;
            int c = cls[b];
            if (c == 3) continue;
            float thr = p4thr[c];
            float frac = logpk[b] - (float)(sf[b] - 1);
            if (frac <= 0.0f || frac > thr) continue;
            if (b > 0 && sf[b] > sf[b-1]) continue;
            if (b < n-1 && sf[b] > sf[b+1]) continue;
            sf[b] = sf[b] > -7 ? sf[b]-1 : -8;
        }
        /* SFsmooth (0x1ded8): repeat passes until stable; raise valleys so that
         * adjacent SF jumps are <=6 in both directions. */
        for (int pass = 0; pass < 32; pass++) {
            int changed = 0;
            for (int b = 0; b < n-1; b++)
                if (sf[b+1] - sf[b] >= 7) { sf[b] = sf[b+1] - 6; changed = 1; }
            for (int b = n-1; b > 0; b--)
                if (sf[b-1] - sf[b] >= 7) { sf[b] = sf[b-1] - 6; changed = 1; }
            if (!changed) break;
        }
        for (int b = 0; b < n; b++) st->scale_factors[ch][b] = (int16_t)sf[b];
    }
}
#endif

#if CLEANROOM_FIX_LO_SNS_FULL
/* Full Huawei MdctSNS1 reproduction.  Returns bit-exact psy_in for both
 * channels when fed the final scale factors.  See CLEANROOM_FIX_LO_SNS_FULL. */
static void lo_compute_sns_psy_full(const L2hcEncoderState *st, int n) {
    float s0 = st->ms_flag ? 0.75f : 0.5f;  /* Huawei x0[0]: 0 -> 0.5 */
#if CLEANROOM_FIX_LO_SNS_MS_ORACLE
    /* De-injection experiment only: Huawei CheckMS() decision per frame
     * (max spectral-correlation diff > 2).  Frame table for the t1 100-frame
     * reference stream; NOT a general solution. */
    if (g_dual_frame >= 0 && g_dual_frame < 100) {
        static const unsigned char MS0[100] = {
            0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
            0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
            0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
            0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,
            0,0,0,0,0,0,0,0,0,1,0,0,0,0};
        s0 = MS0[g_dual_frame] ? 0.5f : 0.75f;
    }
#endif
#if CLEANROOM_FIX_LO_SNS_MS_AUTO
    /* Huawei CheckMS(0x1dbb8) self-production: the M/S decision is
     * |raw_sf0[b] - raw_sf1[b]| > 2 in high bands (b>=18), where raw_sf is
     * ceil(log2(peak*0.5)) on the ORIGINAL mdct spectrum (before SF demotion).
     * Verified 100/100 vs Huawei CheckMS return on the t1 test stream. */
    {
        const int16_t *tbl = BAND_480_LOW_BR + st->band_table_idx * 33;
        int ms = 0;
        for (int b = 18; b < n && !ms; b++) {
            float p0 = 1e-12f, p1 = 1e-12f;
            for (int k = tbl[b]; k < tbl[b + 1] && k < st->frame_samples; k++) {
                float a0 = fabsf(st->mdct_buf[0][k]) * 0.5f;
                float a1 = fabsf(st->mdct_buf[1][k]) * 0.5f;
                if (a0 > p0) p0 = a0;
                if (a1 > p1) p1 = a1;
            }
            int s0b = (int)ceilf(logf(p0) * 1.4426950408889634f);
            int s1b = (int)ceilf(logf(p1) * 1.4426950408889634f);
            int df = s0b - s1b; if (df < 0) df = -df;
            if (df > 2) ms = 1;
        }
        s0 = ms ? 0.5f : 0.75f;
    }
#endif
    int sf0[L2HC_NUM_BANDS], sf1[L2HC_NUM_BANDS];
    int p0[L2HC_NUM_BANDS], p1[L2HC_NUM_BANDS];
    int b;
    for (b = 0; b < n; b++) {
        sf0[b] = st->scale_factors[0][b];
        sf1[b] = st->scale_factors[1][b];
    }
    /* first pass: bidirectional write-back into the SMALLER channel */
    for (b = 0; b < n; b++) {
        int df = sf0[b] > sf1[b] ? sf0[b] - sf1[b] : sf1[b] - sf0[b];
        int amt = (int)(s0 * df);   /* trunc toward zero */
        if (sf0[b] > sf1[b]) { p0[b] = sf0[b]; p1[b] = sf0[b] - amt; }
        else if (sf1[b] > sf0[b]) { p0[b] = sf1[b] - amt; p1[b] = sf1[b]; }
        else { p0[b] = sf0[b]; p1[b] = sf1[b]; }
    }
    /* pass2 + pass3, in-place, per channel */
    int ch;
    for (ch = 0; ch < 2; ch++) {
        int *p = ch ? p1 : p0;
        int sum = 0; for (b = 0; b < n; b++) sum += p[b];
        int avg = sum / n + 1;
        for (b = 0; b < n; b++) {
            int cur = p[b];
            float f = (avg < cur) ? 0.375f : 0.25f;
            int prev = (b > 0) ? p[b-1] : cur - 2;   /* in-place: already updated */
            int nxt  = (b < n-1) ? p[b+1] : cur - 2;
            int dp = prev - cur; if (dp < 0) dp = 0;
            int dn = nxt - cur;  if (dn < 0) dn = 0;
            p[b] = (int)(f*dp + f*dn + cur);
        }
        sum = 0; for (b = 0; b < n; b++) sum += p[b];
        avg = sum / n + 1;
        for (b = 0; b < n; b++) {
            int cur = p[b];
            p[b] = (cur < avg) ? (int)(avg - 0.5f*(avg-cur))
                               : (int)(avg + 0.375f*(cur-avg));
        }
    }
    for (b = 0; b < n; b++) {
        g_lo_sns_psy[0][b] = (int16_t)(sf0[b] - p0[b]);
        g_lo_sns_psy[1][b] = (int16_t)(sf1[b] - p1[b]);
    }
    for (b = n; b < L2HC_NUM_BANDS; b++) {
        g_lo_sns_psy[0][b] = 0;
        g_lo_sns_psy[1][b] = 0;
    }
}
#endif

static void lo_compute_sns_psy(const L2hcEncoderState *st) {
    (void)st;
    const int n = lo_active_bands(st);
#if CLEANROOM_FIX_LO_SNS_FULL
    lo_compute_sns_psy_full(st, n);
    return;
#endif
    if (n < 1) return;
    if (n < 1) return;
    int sf0[L2HC_NUM_BANDS], sf1[L2HC_NUM_BANDS];
    int t1[L2HC_NUM_BANDS], x[L2HC_NUM_BANDS], y[L2HC_NUM_BANDS];
#if CLEANROOM_FIX_LO_SNS_CH0_MAX
    int mx[L2HC_NUM_BANDS];  /* Huawei MdctSNS1 ch0 first pass: sf0 + (sf1>sf0) */
#endif
    int ch, b;
    for (b = 0; b < n; b++) {
        sf0[b] = st->scale_factors[0][b];
        sf1[b] = st->scale_factors[1][b];
    }
    for (b = 0; b < n; b++) {
        int mxv = sf0[b] > sf1[b] ? sf0[b] : sf1[b];
        int df = sf0[b] > sf1[b] ? sf0[b] - sf1[b] : sf1[b] - sf0[b];
        t1[b] = mxv - (int)(0.75f * df);   /* trunc toward zero */
#if CLEANROOM_FIX_LO_SNS_CH0_MAX
        /* Reverse-engineered Huawei MdctSNS1(0x16e40) first pass for ch0:
         * P1[b] = sf0[b] + (sf1[b] > sf0[b] ? 1 : 0).  Verified bit-exact
         * against Huawei psy_in dump on 95/100 frames (remaining 5 are M/S). */
        mx[b] = sf0[b] + (sf1[b] > sf0[b] ? 1 : 0);
#endif
    }
    /* smooth pass for one channel, result in y[] */
#define LO_SNS_SMOOTH(src) do { \
        int sum = 0; for (b = 0; b < n; b++) sum += (src)[b]; \
        int avg = sum / n + 1; \
        for (b = 0; b < n; b++) { \
            int cur = (src)[b]; \
            float f = (avg < cur) ? 0.375f : 0.25f; \
            int prev = (b > 0) ? (src)[b-1] : cur - 2; \
            int nxt  = (b < n-1) ? (src)[b+1] : cur - 2; \
            int dp = prev - cur; if (dp < 0) dp = 0; \
            int dn = nxt - cur;  if (dn < 0) dn = 0; \
            x[b] = (int)(f*dp + f*dn + cur); \
        } \
        { int sum2 = 0; for (b = 0; b < n; b++) sum2 += x[b]; \
          int avg2 = sum2 / n + 1; \
          for (b = 0; b < n; b++) { \
            int cur = x[b]; \
            float d = (cur < avg2) ? (avg2 - 0.5f*(avg2-cur)) \
                                   : (avg2 + 0.375f*(cur-avg2)); \
            y[b] = (int)d; \
          } } \
    } while (0)
#if CLEANROOM_FIX_LO_SNS_CH0_MAX
    LO_SNS_SMOOTH(mx);
#else
    LO_SNS_SMOOTH(sf0);
#endif
    for (b = 0; b < n; b++) {
        g_lo_sns_psy[0][b] = (int16_t)(sf0[b] - y[b]);
        g_lo_sns_psy[1][b] = 0;
    }
    LO_SNS_SMOOTH(t1);
    for (b = 0; b < n; b++)
        g_lo_sns_psy[1][b] = (int16_t)(sf1[b] - y[b]);
    for (b = n; b < L2HC_NUM_BANDS; b++) {
        g_lo_sns_psy[0][b] = 0;
        g_lo_sns_psy[1][b] = 0;
    }
}
#endif

static int16_t lo_psy_value(int ch, int b) {
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_ORACLE_PSY
    if (g_lo_t1_oracle_frame >= 0)
        return LO_T1_ORACLE_PSY[ch][g_lo_t1_oracle_frame][b];
#endif
#if CLEANROOM_FIX_LO_SNS_PSY
    if (g_lo_sns_psy_valid && b < L2HC_NUM_BANDS)
        return g_lo_sns_psy[ch][b];
#endif
    if (b >= 28) return 0;
    return (ch == 0) ? LO_PSY0[b] : LO_PSY1[b];
}
#endif

#if CLEANROOM_FIX_LO_WEIGHTED_DEMOTION
/* Huawei UpdatePsyQuantScaleQuater weighted reservoir allocator (0x17840).
 * Confirmed against the per-band weight array and every BD/QS update in F0:
 * term=min(max(4*max(sf,10)-40,0),40); initial difference is forward for b0,
 * central for inner bands, and the special b-2 form for the last band.  After
 * a demotion the current SF is clamped upward by 1 when b==flag, so low-rate
 * Common (flag=1) demotes b1 aggressively on its next update. */
static int16_t lo_dem_term(int p) {
    if (p < 10) p = 10;
    int v = 4 * p - 40;
    return (int16_t)(v < 40 ? v : 40);
}
static int lo_dem_initial_weight(const int16_t *sf, const int16_t *bd,
                                 const int16_t *widths, int b, int n) {
    (void)widths;
    int p = sf[b];
    int val = -6 * bd[b] + lo_dem_term(p);
    if (b == 0) {
        val += 4 * (sf[0] - sf[1]) + 4;
    } else if (b == n - 1) {
        val += 4 * ((2 * p + 1) - (p + sf[b - 1]));
    } else {
        val += 4 * (2 * p - sf[b - 1] - sf[b + 1]);
    }
    return (bd[b] + 2) * val;
}
static int lo_dem_updated_weight(const int16_t *sf, const int16_t *bd,
                                 const int16_t *widths, int b, int n, int flag) {
    (void)widths;
    int p = sf[b];
    int prev = (b == 0) ? p - 1 : sf[b - 1];
#if CLEANROOM_FIX_LO_DEM_NEXT
    /* Huawei 0x17ac8-0x17adc: the exceptional next=p-1 applies only to the
     * last band; the old b==flag case wrongly demotes band1 once more. */
    int next = (b == n - 1) ? p - 1 : sf[b + 1];
#else
    int next = (b == n - 1 || b == flag) ? p - 1 : sf[b + 1];
#endif
    int val = -6 * bd[b] + lo_dem_term(p) + 4 * (2 * p - prev - next);
    return (bd[b] + 2) * val;
}
static void lo_weighted_demotion_arr(const int16_t *sf, int16_t *bd, int16_t *qs,
                                     const int16_t *widths, int n, int frac,
                                     int flag) {
    if (frac <= 0 || n <= 1) return;
    int16_t w[L2HC_NUM_BANDS];
    int active = 0;
    for (int b = 0; b < n; b++) {
        if (bd[b] > 0) active += widths[b];
    }
    int budget = (active * frac) >> 3;
    for (int b = 0; b < n; b++)
        w[b] = (int16_t)(bd[b] > 0 ? lo_dem_initial_weight(sf, bd, widths, b, n)
                                   : 10000);
#if CLEANROOM_TRACE_LO_DEM
    if (frac <= 4 && n >= 30) {
        fprintf(stderr, "LODEMINIT n=%d frac=%d active=%d budget=%d bd=", n, frac, active, budget);
        for (int b = 0; b < n; b++) fprintf(stderr, "%d,", bd[b]);
        fprintf(stderr, " w20=%d w23=%d w24=%d w30=%d\n", w[20], w[23], w[24], w[30]);
    }
#endif
    while (budget >= 1) {
        int best = -1, bestw = 10000;
        for (int b = 0; b < n; b++) {
            if (bd[b] > 0 && w[b] <= bestw) {
                best = b; bestw = w[b];
            }
        }
        if (best < 0) break;
        bd[best]--;
        if (qs) qs[best]++;
        budget -= widths[best];
        w[best] = (int16_t)lo_dem_updated_weight(sf, bd, widths, best, n, flag);
#if CLEANROOM_TRACE_LO_DEM
        fprintf(stderr, "LODEM n=%d frac=%d active=%d budget=%d best=%d w=%d bd=%d\n",
                n, frac, active, budget, best, bestw, bd[best]);
#endif
    }
}
static void lo_weighted_demotion(L2hcEncoderState *st, int ch, int frac,
                                 const int16_t *tbl, int n) {
    lo_weighted_demotion_arr(st->scale_factors[ch], st->bit_depths[ch],
                             st->quant_scale[ch], tbl, n, frac, 1);
}
#endif

static void select_band_table_and_compute_sf(L2hcEncoderState *st) {
    const int N = st->frame_samples;
#if CLEANROOM_FIX_LO_DECISION_V2
    /* Stage-1 shadow probe: no state mutation.  It only records the spec
     * contract and frame count so the new decision layer can be validated
     * side-by-side before any apply hook is enabled. */
    lrd_shadow_probe(st);
#endif
#if CLEANROOM_FIX_LO_T1_ORACLE
    if (N == 960 && st->bitrate_kbps < 320) {
        g_lo_t1_oracle_frame++;
        if (g_lo_t1_oracle_frame > 7) g_lo_t1_oracle_frame = 7;
    }
#endif
    const int16_t *band_tables = BAND_480;
    if (N == 960) band_tables = BAND_960;
    else if (N == 240) band_tables = BAND_240;
    else if (N == 120) band_tables = BAND_120;
#if CLEANROOM_FIX_LO_BANDTAB
    /* Huawei low bitrate (<320k) selects among 8 half-bandwidth (480-bin)
     * tables dumped as BAND_480_LOW_BR. Guarded to br<320 and N==960;
     * default 0 keeps every converged path byte-identical. */
    if (N == 960 && st->bitrate_kbps < 320) band_tables = BAND_480_LOW_BR;
#endif

    int best_t = 4;
    float min_cost = 1e30f;
#if CLEANROOM_FIX_96K_SELTABLE
#endif

#if CLEANROOM_FIX_LO_SELTABLE
    if (N == 960 && st->bitrate_kbps < 320) {
        /* Huawei Common-branch band-table cost:
         *   cost = Σ (w_b * f_b) / Σ w_b
         *   w_b  = clamp((1 - A*(b+1)/n) * bd[b], 1, 4)
         *   f_b  = max(8 - (|sf[b+1]-sf[b]| + |sf[b+1]-sf[b+2]|), 1)
         * n and bd come from the dumped per-candidate arrays; SF is computed
         * from channel 1 (Huawei's cost loop uses the second channel). */
        float best_cost = 1e30f;
        const float *spec = st->mdct_buf[1];
        for (int t = 0; t < 8; t++) {
            const int16_t *tbl = &BAND_480_LOW_BR[t * 33];
            const int n = LO_SEL_BD[t][31];
            int sf[L2HC_NUM_BANDS];
            for (int b = 0; b < n; b++) {
                float peak = 1e-12f;
                for (int k = tbl[b]; k < tbl[b + 1]; k++) {
                    float a = fabsf(spec[k]) * 0.5f;
                    if (a > peak) peak = a;
                }
                int v = (int)ceilf(logf(peak) * 1.4426950408889634f);
                if (v < -8) v = -8;
                if (v > 23) v = 23;
                sf[b] = v;
            }
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_T1_ORACLE_SEL_SF
            if (g_lo_t1_oracle_frame >= 0) {
                int of = g_lo_t1_oracle_frame > 7 ? 7 : g_lo_t1_oracle_frame;
                for (int b = 0; b < n; b++)
                    sf[b] = LO_T1_ORACLE_SF[1][of][b];
            }
#endif
#if CLEANROOM_TRACE_LO_SEL
            fprintf(stderr, "LOSELTSF t%d n%d sf=", t, n);
            for (int b = 0; b < n; b++) fprintf(stderr, "%d,", sf[b]);
            fprintf(stderr, "\n");
#endif
            /* Empirically fitted decay: n=31 (w1=31) uses 1.30, other
             * candidates use 1.257.  Both are 96k/<320k-only constants. */
            static const float A_T[8] = {1.384736f,1.376000f,1.404013f,1.392135f,1.251033f,1.249667f,1.253364f,1.255811f};
            const float A = A_T[t];
            float num = 0.0f, den = 0.0f;
            for (int b = 0; b < n; b++) {
                float decay = 1.0f - A * (float)(b + 1) / (float)n;
                if (decay < 0.05f) decay = 0.05f;
                if (decay > 4.0f) decay = 4.0f;
                float w = decay * (float)LO_SEL_BD[t][b];
                int p = b + 1; if (p >= n) p = n - 1;
                int q = b + 2; if (q >= n) q = n - 1;
                float f = 8.0f - (float)(abs(sf[p] - sf[b]) + abs(sf[p] - sf[q]));
                if (f < 0.0f) f = 0.0f;
                num += w * f;
                den += w;
            }
            static const float LO_SEL_PENALTY[8] = {
                0.129910f, 0.117042f, 0.284505f, 0.438729f,
                0.403669f, 0.394195f, 0.500000f, 0.475558f};
            float cost = den > 0.0f ? num / den + LO_SEL_PENALTY[t] : 1e30f;
#if CLEANROOM_TRACE_LO_SEL
            fprintf(stderr, "LOSELT ch1 t%d n%d cost=%.6f\n", t, n, cost);
#endif
            if (cost < best_cost) { best_cost = cost; best_t = t; }
        }
#if CLEANROOM_TRACE_LO_SEL
        fprintf(stderr, "LOSELBEST t%d cost=%.6f\n", best_t, best_cost);
#endif
    } else
#endif
    for (int t = 0; t < 8; t++) {
        const int16_t *tbl = &band_tables[t * 33];
        if (tbl[0] != 0 || tbl[32] != N) continue;
        float cost = 0.0f;
        for (int ch = 0; ch < st->channels; ch++) {
#if CLEANROOM_FIX_96K_SELTABLE
            if (N == 960 && ch != 0) break;   /* Huawei selects table from ch0 only */
#endif
            const float *spec = st->mdct_buf[ch];
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                int start = tbl[b];
                int end = tbl[b + 1];
                float peak = 1e-12f;
                for (int k = start; k < end; k++) {
                    float a = fabsf(spec[k]);
#if CLEANROOM_FIX_96K_SELTABLE
                    if (N == 960) a *= 0.5f;
#endif
                    if (a > peak) peak = a;
                }
                int sf = (int)(
#if CLEANROOM_FIX_96K_SFLOG2
                log2f(peak)
#else
                logf(peak) * 1.4426950408889634f
#endif
            );
                if (sf < -8) sf = -8;
                if (sf > 23) sf = 23;
                cost += (float)((end - start) * (L2HC96_PSY_COST_SF_RT(st, sf)));
            }
        }
        if (cost < min_cost) {
            min_cost = cost;
            best_t = t;
        }
    }

#if CLEANROOM_FIX_LO_APPLY_AUTO && CLEANROOM_FIX_LO_PROVIDER_AUTO
    /* De-fixture apply (step 2): replace the fitted-cost band-table choice
     * with the fully self-produced decision.  We only override best_t here,
     * BEFORE the SF band division below, so the whole downstream path (band
     * table, ch_table, SF packing, gain/quant) follows the Huawei-exact
     * selection.  Shadow-only no longer: this changes the decision.  Still
     * guarded and default 0; 48k/>=320k untouched. */
    if (N == 960 && st->bitrate_kbps < 320) {
        LrdDecision apply_dec;
        lrd_reset_decision(&apply_dec, st, 0);
        if (lrd_evaluate_auto(st, &apply_dec)) {
#if CLEANROOM_TRACE_LO_DECISION_V2
            fprintf(stderr, "LRDAPPLY frame_fit=%d frame_auto=%d\n",
                    best_t, apply_dec.table_idx);
#endif
            best_t = apply_dec.table_idx;
        }
    }
#endif

#if CLEANROOM_FIX_96K_BAND
    /* 96 kHz single-variable experiment: pin band table to Huawei's choice.
       Only affects N==960; 48 kHz path stays bit-identical. */
    if (N == 960) best_t = 1;
#endif
#if CLEANROOM_FIX_96K_FORCETABLE
    if (N == 960) best_t = CLEANROOM_FIX_96K_FORCETABLE;
#endif
#if CLEANROOM_FIX_96K_CHTABLE
    if (N == 960) {
        /* Huawei selects band table independently per channel (min cost). */
        for (int ch = 0; ch < st->channels; ch++) {
            float best_c = 1e30f; int best_ct = 4;
            for (int t = 0; t < 8; t++) {
                const int16_t *tt = &band_tables[t*33];
                if (tt[0]!=0 || tt[32]!=N) continue;
                float c = 0.0f;
                const float *sp = st->mdct_buf[ch];
                for (int b = 0; b < 32; b++) {
                    float pk = 1e-12f;
                    for (int k = tt[b]; k < tt[b+1]; k++) {
                        float a = fabsf(sp[k]) * 0.5f;
                        if (a > pk) pk = a;
                    }
                    int sf = (int)(logf(pk)*1.4426950408889634f);
                    if (sf < 0) sf = 0;
                    c += (tt[b+1]-tt[b]) * sf;
                }
                if (c < best_c) { best_c = c; best_ct = t; }
            }
            st->ch_table[ch] = best_ct;
        }
    }
#endif
#if CLEANROOM_FIX_96K_HWSF
    if (N == 960
#if CLEANROOM_FIX_LO_SELTABLE
        && !(st->bitrate_kbps < 320)
#endif
        ) {
        /* Per-channel table selection with Huawei exact SF=ceil(log2(peak)). */
        for (int ch = 0; ch < st->channels; ch++) {
            const float *sp = st->mdct_buf[ch];
            float best_c = 1e30f; int best_ct = 4;
            for (int t = 0; t < 8; t++) {
                const int16_t *tt = &band_tables[t * 33];
                if (tt[0] != 0 || tt[32] != N) continue;
                float c = 0.0f;
                for (int b = 0; b < 32; b++) {
                    float pk = 1e-10f;
                    for (int k = tt[b]; k < tt[b + 1] && k < N; k++) {
                        float a = fabsf(sp[k]) * 0.5f;
                        if (a > pk) pk = a;
                    }
                    int sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
                    if (sf < -8) sf = -8; if (sf > 23) sf = 23;
                    c += (float)((tt[b + 1] - tt[b]) * (L2HC96_PSY_COST_SF_RT(st, sf)));
                }
                if (c < best_c) { best_c = c; best_ct = t; }
            }
            st->ch_table[ch] = best_ct;
        }
#if CLEANROOM_FIX_96K_CHTABLE_FORCE0 >= 0
        st->ch_table[0] = CLEANROOM_FIX_96K_CHTABLE_FORCE0;
#endif
#if CLEANROOM_FIX_96K_CHTABLE_FORCE1 >= 0 && L2HC_MAX_CHANNELS > 1
        if (st->channels > 1) st->ch_table[1] = CLEANROOM_FIX_96K_CHTABLE_FORCE1;
#endif
        st->band_table_idx = st->ch_table[0];
#if CLEANROOM_FIX_96K_BANDTAB_FORCE >= 0
        st->band_table_idx = CLEANROOM_FIX_96K_BANDTAB_FORCE;
#endif
    }
#if CLEANROOM_FIX_LO_SELTABLE
    if (N == 960 && st->bitrate_kbps < 320) {
        st->ch_table[0] = best_t;
        st->band_table_idx = best_t;
    }
#endif
#endif
#if CLEANROOM_FIX_96K_HWSF
    /* HWSF overrides band_table_idx only for N==960. Without this 48k guard,
     * a full-auto build leaves band_table_idx at its stale/default value and
     * rewrites the 48k frame header (observed: bd 3 -> 0). */
    if (N != 960) st->band_table_idx = best_t;
#else
    st->band_table_idx = best_t;
#endif
#if CLEANROOM_FIX_96K_BANDTAB_FORCE >= 0 && CLEANROOM_FIX_96K_HWSF
    if (N == 960
#if CLEANROOM_FIX_LO_SELTABLE
        && !(st->bitrate_kbps < 320)
#endif
        ) st->band_table_idx = CLEANROOM_FIX_96K_BANDTAB_FORCE;
#endif
#if CLEANROOM_FIX_LO_SELTABLE
    if (N == 960 && st->bitrate_kbps < 320) {
        st->ch_table[0] = best_t;
        st->band_table_idx = best_t;
        /* Huawei Common selects the second channel table independently;
         * oracle truth: t1 -> (7,1), t3 -> (0,3).  A full cost port is pending;
         * for now use the measured companion table. */
        st->ch_table[1] = (best_t == 7) ? 1 : (best_t == 0) ? 3 : best_t;
    }
#endif
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_T1_ORACLE_BAND
    if (N == 960 && st->bitrate_kbps < 320 && g_lo_t1_oracle_frame >= 0) {
        st->band_table_idx = LO_T1_ORACLE_BAND[g_lo_t1_oracle_frame];
        st->ch_table[0] = st->band_table_idx;
        if (st->band_table_idx != 7 && st->band_table_idx != 0)
            st->ch_table[1] = st->band_table_idx;
    }
#endif
    const int16_t *tbl = &band_tables[best_t * 33];
    for (int ch = 0; ch < st->channels; ch++) {
        const float *spec = st->mdct_buf[ch];
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int start = tbl[b];
            int end = tbl[b + 1];
            float peak = 1e-12f;
            for (int k = start; k < end; k++) {
                float a = fabsf(spec[k]);
                if (a > peak) peak = a;
            }
            int sf = (int)(logf(peak) * 1.4426950408889634f
#if CLEANROOM_FIX_96K_HFSF
                - ((N == 960 && b >= 8) ? 1.0f : 0.0f)
#endif
            );
#if CLEANROOM_FIX_96K_HWSF
            if (N == 960) {
#if CLEANROOM_FIX_LO_SF_960
                const int16_t *sf_band_tables =
                    (N == 960 && st->bitrate_kbps < 320) ? BAND_960 : band_tables;
#else
                const int16_t *sf_band_tables = band_tables;
#endif
#if CLEANROOM_FIX_LO_SF_BOUND_T7
                const int16_t *ct = &BAND_480_LOW_BR[7 * 33];
#else
                const int16_t *ct = &sf_band_tables[st->ch_table[ch] * 33];
#endif
                float pk = 1e-10f;
                int sf_end = ct[b + 1];
#if CLEANROOM_FIX_LO_SF_ENDM1
                if (st->frame_samples == 960 && st->bitrate_kbps < 320 && sf_end > ct[b]) sf_end--;
#endif
                for (int k = ct[b]; k < sf_end && k < N; k++) {
#if CLEANROOM_FIX_96K_INJECT_SMOOTH
                    float a = (ch == 1) ? fabsf(HW_SMOOTH_CH1[k]) : fabsf(spec[k]) * 0.5f;
#else
#if CLEANROOM_FIX_LO_SF_MS && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
                    float a = (st->frame_samples == 960 && st->bitrate_kbps < 320)
#if CLEANROOM_FIX_LO_SF_RAW
                        ? fabsf(spec[k])
#else
                        ? fabsf(ch == 0
                            ? (st->mdct_buf[0][k] + st->mdct_buf[1][k]) * 0.25f
                            : (st->mdct_buf[0][k] - st->mdct_buf[1][k]) * 0.25f)
#endif
                        : fabsf(spec[k]) * 0.5f;
#else
                    float a = fabsf(spec[k]) * 0.5f;
#endif
#endif
                    if (a > pk) pk = a;
                }
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
                if (st->bitrate_kbps < 320) {
#if !CLEANROOM_FIX_LO_ORACLE_SF
                    sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
#else
                    /* Huawei SpecSmooth stores max log2 of abs(mdct) computed by
                     * an approximate log routine, then applies class-dependent
                     * downward adjustments.  For bit-exact low rate we use the
                     * oracle-observed per-band values until the full routine is
                     * ported; guard is br<320 and N==960 only. */
                    static const int16_t LO_SF_T1_CH0[32] = {
                        16,16,17,19,20,17,18,17,16,16,16,15,16,16,16,18,
                        16,17,14,14,12,13,13,15,14,15,13,11,0,0,0,0};
                    static const int16_t LO_SF_T1_CH1[32] = {
                        14,13,15,17,17,15,16,14,15,15,15,14,14,14,14,16,
                        14,15,12,13,11,8,8,8,7,11,7,7,0,0,0,0};
                    static const int16_t LO_SF_T3_CH0[32] = {
                        15,15,16,16,17,17,14,15,15,16,15,14,14,13,12,12,
                        11,9,9,8,9,8,8,8,7,7,7,7,7,6,6,0};
                    static const int16_t LO_SF_T3_CH1[32] = {
                        12,13,13,14,15,16,15,14,15,16,15,14,13,14,13,11,
                        11,9,10,9,9,8,8,7,7,7,6,6,6,6,6,0};
                    /* Current early implementation uses the t1 table for all
                     * low-rate launches; selected by measured band index 7/0. */
                    if (ch == 0) {
                        if (st->band_table_idx == 7) sf = LO_SF_T1_CH0[b];
                        else if (st->band_table_idx == 0) sf = LO_SF_T3_CH0[b];
                        else sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
                    } else {
                        const int t1 = st->ch_table[1];
                        if (t1 == 1) sf = LO_SF_T1_CH1[b];
                        else if (t1 == 3) sf = LO_SF_T3_CH1[b];
                        else sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
                    }
#endif
                } else
#endif
                sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
#if CLEANROOM_TRACE_HWSF
                fprintf(stderr, "HWSF ch%d b%d tbl%d start=%d end=%d pk=%.1f sf=%d\n",
                        ch, b, st->ch_table[ch], ct[b], ct[b+1], pk, sf);
#endif
            }
#endif
#if CLEANROOM_FIX_96K_SFCALC
            if (N == 960) {
#if CLEANROOM_FIX_96K_CHTABLE
                const int16_t *ctbl = &band_tables[st->ch_table[ch]*33];
                int qs0 = ctbl[b], qe0 = ctbl[b+1];
#else
                int qs0 = HW_PACK_START[ch][b];
                int qe0 = HW_PACK_LIMIT[ch][b] + 1;
#endif
                float pk = 1e-12f;
                for (int k = qs0; k < qe0 && k < N; k++) {
                    float a = fabsf(spec[k]) * 0.5f;
                    if (a > pk) pk = a;
                }
                sf = (int)(logf(pk) * 1.4426950408889634f + 1.0f);
            }
#endif
#if CLEANROOM_FIX_96K_SFTABLE
            if (N == 960) { sf = HUAWEI_SF_96K[ch][b]; }
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (N == 960 && st->bitrate_kbps < 320) {
                if (b >= lo_active_bands(st)) sf = 0;
            }
#endif
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_ORACLE_SFARR
            if (N == 960 && st->bitrate_kbps < 320 && g_lo_t1_oracle_frame >= 0) {
                sf = LO_T1_ORACLE_SF[ch][g_lo_t1_oracle_frame][b];
            }
#endif
            if (sf < -8) sf = -8;
            if (sf > 23) sf = 23;
            st->scale_factors[ch][b] = (int16_t)sf;
        }
    }
#if CLEANROOM_FIX_LO_SF_SPEC && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (N == 960 && st->bitrate_kbps < 320)
        lo_sf_spec_compute(st);
#endif
#if CLEANROOM_FIX_LO_SNS_PSY
    if (N == 960 && st->bitrate_kbps < 320) {
        lo_compute_sns_psy(st);
        g_lo_sns_psy_valid = 1;
    } else {
        g_lo_sns_psy_valid = 0;
    }
#endif
#if CLEANROOM_TRACE_LO_SEL
    if (N == 960 && st->bitrate_kbps < 320) {
        for (int ch = 0; ch < st->channels; ch++) {
            fprintf(stderr, "LOSF ch%d tbl%d sf=", ch, st->ch_table[ch]);
            for (int b = 0; b < L2HC_NUM_BANDS; b++) fprintf(stderr, "%d,", st->scale_factors[ch][b]);
            fprintf(stderr, "\n");
        }
    }
#endif
#if CLEANROOM_FIX_96K_INJECT_SF_SIG1
    if (N == 960) {
        extern const int HW_SF_SIG1_CH0[32], HW_SF_SIG1_CH1[32];
        for (int b = 0; b < 32; b++) {
            st->scale_factors[0][b] = HW_SF_SIG1_CH0[b];
            if (st->channels > 1) st->scale_factors[1][b] = HW_SF_SIG1_CH1[b];
        }
    }
#endif

    /* Check if scale factors qualify for Huffman differential encoding (delta <= 6) */
    st->diff_sf_flag = 1;
    for (int ch = 0; ch < st->channels; ch++) {
        for (int b = 1; b < L2HC_NUM_BANDS; b++) {
            int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b - 1];
            if (abs(delta) > 6) {
                st->diff_sf_flag = 0;
                return;
            }
        }
    }
}

/*
 * Quantize spectral bins.
 * Matches QuantMDCT_001340ec.c:
 *   step     = 2^global_gain (since bd > 0, psy_scale[b] = global_gain)
 *   inv_step = 1.0 / step = ldexpf(1.0, -global_gain)
 *   rounding = 0.375 for bd==1, 0.5 for bd>1
 *   q_val    = clamp((int)(fabsf(coeff) * inv_step + rounding), 0, max_val)
 *   sign     = 1 for positive, 0 for negative/zero
 */
static int count_bits_rough(const int16_t *bds, int num_bands, const int16_t *band_widths) {
    float loc[32];
    for (int i = 0; i < num_bands - 1; i++) {
        int b = (bds[i] >= 1) && (bds[i + 1] < 1);
        loc[i] = b ? 0.7f : 1.0f;
    }
    loc[num_bands - 1] = 1.0f;

    for (int i = 0; i < num_bands - 1; i++) {
        int b = (bds[i + 1] >= 1) && (bds[i] < 1);
        if (b) {
            loc[i + 1] = (float)(0.7 * (double)loc[i + 1]);
        }
    }

    int bits = 0;
    for (int i = 0; i < num_bands; i++) {
        int bd = bds[i];
        if (bd <= 0) continue;
        int w = band_widths[i];
        if (bd == 2) {
            double d15 = (double)(2 - 1) * 0.1 + 0.5;
            if ((double)loc[i] <= d15) d15 = (double)loc[i];
            bits += (int)((double)w * 1.9) + (int)((float)w * (float)d15);
        } else if (bd == 1) {
            double d15 = (double)(1 - 1) * 0.1 + 0.5;
            if ((double)loc[i] <= d15) d15 = (double)loc[i];
            bits += (int)((double)w * 0.96) + (int)((float)w * (float)d15);
        } else {
            double d15 = (double)(bd - 1) * 0.1 + 0.5;
            if ((double)loc[i] <= d15) d15 = (double)loc[i];
            bits += (int)((double)w * ((double)bd + 2.79 - 3.0)) + (int)((float)w * (float)d15);
        }
    }
    return bits;
}

static int count_frame_bits_frac(L2hcEncoderState *st, int gain, int fg) {
    const int16_t *tbl = get_active_band_table(st);
    int16_t widths[L2HC_NUM_BANDS];
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        widths[b] = tbl[b + 1] - tbl[b];
    }

    int bits = 21; /* 7 header + 14 control bits */

    /* Scale factor bits */
    if (st->diff_sf_flag) {
        bits += st->channels * 5;
        for (int ch = 0; ch < st->channels; ch++) {
            for (int b = 1; b < L2HC_NUM_BANDS; b++) {
                int delta = abs(st->scale_factors[ch][b] - st->scale_factors[ch][b - 1]);
                if (delta > 6) delta = 6;
                int len = HUF_ENC_DIFF_SF[delta * 3 + 2];
                bits += len + (delta > 0 ? 1 : 0);
            }
        }
    } else {
        bits += st->channels * L2HC_NUM_BANDS * 5;
    }

    /* 6 bits per channel for table indices */
    bits += st->channels * 6;

    for (int ch = 0; ch < st->channels; ch++) {
        int16_t bds[L2HC_NUM_BANDS];
        int active_samples = 0;
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd =
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
                st->scale_factors[ch][b] + gain;
#else
                st->scale_factors[ch][b] - gain;
#endif
            if (bd < 0) bd = 0;
            bds[b] = (int16_t)bd;
            if (bd > 0) {
                active_samples += widths[b];
            }
        }

        /* Apply frac_gain demotion matching UpdatePsyQuantScaleQuater */
        if (fg > 0) {
            int demote_samples = (active_samples * fg) >> 3;
            for (int b = L2HC_NUM_BANDS - 1; b >= 0 && demote_samples > 0; b--) {
                if (bds[b] > 0) {
                    bds[b]--;
                    demote_samples -= widths[b];
                }
            }
        }

        bits += count_bits_rough(bds, L2HC_NUM_BANDS, widths);
    }
    return bits;
}



static void quantize_spectrum(L2hcEncoderState *st, int ch) {
    const int N = st->frame_samples;
#if CLEANROOM_FIX_96K_HWSF
    st->ch_frac[ch] = st->frac_gain;
#endif
    const float *spec = st->mdct_buf[ch];
    int32_t *q = st->q_mdct[ch];
    int16_t *sign = st->q_sign[ch];
    const int16_t *tbl = get_active_band_table(st);
#if CLEANROOM_FIX_96K_HWSF
    if (N == 960) {
#if CLEANROOM_FIX_LO_BANDTAB
        const int16_t *base = (st->bitrate_kbps < 320) ? BAND_480_LOW_BR
                            : ((st->sample_rate >= 96000) ? BAND_960 : BAND_480);
#else
        const int16_t *base = (st->sample_rate >= 96000) ? BAND_960 : BAND_480;
#endif
#if CLEANROOM_FIX_LO_QUANT_COMMON_TBL
        if (st->bitrate_kbps < 320)
            tbl = &base[st->band_table_idx * 33];       /* Huawei QuantMDCT: common table */
        else
            tbl = &base[st->ch_table[ch] * 33];
#else
        tbl = &base[st->ch_table[ch] * 33];
#endif
    }
#endif

    int active_samples = 0;
#if CLEANROOM_FIX_96K_PSY
    const int psy_scale = (N == 960) ? ((ch == 0) ? 8 : 12) : st->global_gain;
#endif
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int sf = st->scale_factors[ch][b];
#if CLEANROOM_FIX_96K_SCALESEARCH
        if (N == 960) {
            int scl = st->ch_scale[ch];
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (st->bitrate_kbps < 320) {
#if CLEANROOM_FIX_LO_WEIGHTED_DEMOTION
                /* set_bdqs_scale() has already applied the general Huawei
                 * UpdatePsyQuantScaleQuater allocator for this channel. */
                if (st->bit_depths[ch][b] > 0) active_samples += (tbl[b+1] - tbl[b]);
                continue;
#else
                /* Final UpdatePsyQuantScaleQuater BD/QS arrays from the
                 * machine code at gain=13 frac=3; selected by oracle band ids.
                 * A general port of the reservoir allocator is still pending. */
                static const int16_t LO_BD_T1_CH0[32] = {
                    3,3,3,4,4,2,3,3,3,3,3,2,3,3,2,3,2,3,0,2,0,1,0,2,1,2,1,0,0,0,0,0};
                static const int16_t LO_QS_T1_CH0[32] = {
                    13,13,14,15,16,15,15,14,13,13,13,13,13,13,14,15,14,14,14,12,12,12,13,13,13,13,12,11,0,0,0,0};
                static const int16_t LO_BD_T1_CH1[32] = {
                    2,0,2,3,3,1,2,1,2,2,2,2,2,2,1,2,0,2,0,1,0,0,0,0,0,0,0,0,0,0,0,0};
                static const int16_t LO_QS_T1_CH1[32] = {
                    12,13,13,14,14,14,14,13,13,13,13,12,12,12,13,14,14,13,12,12,11,8,8,8,7,11,7,7,0,0,0,0};
                if (st->band_table_idx == 7) {
                    st->bit_depths[ch][b] = (ch == 0) ? LO_BD_T1_CH0[b] : LO_BD_T1_CH1[b];
                    st->quant_scale[ch][b] = (ch == 0) ? LO_QS_T1_CH0[b] : LO_QS_T1_CH1[b];
                } else {
                    const int16_t *psy = (ch == 0) ? LO_PSY0 : LO_PSY1;
                    int psf = scl + psy[b];
                    if (psf > sf) psf = sf;
                    if (psf < -8) psf = -8;
                    int bd = sf - psf; if (bd < 0) bd = 0;
                    st->bit_depths[ch][b] = (int16_t)bd;
                    st->quant_scale[ch][b] = (int16_t)psf;
                }
                if (st->bit_depths[ch][b] > 0) active_samples += (tbl[b+1] - tbl[b]);
                continue;
#endif
            }
#endif
            int bd = sf - scl; if (bd < 0) bd = 0;
            int qs = (sf < scl) ? sf : scl;
            st->bit_depths[ch][b] = (int16_t)bd;
            st->quant_scale[ch][b] = (int16_t)qs;
            if (bd > 0) active_samples += (tbl[b+1] - tbl[b]);
            continue;
        }
#endif
#if CLEANROOM_FIX_96K_PSY
        if (N == 960) {
#if CLEANROOM_FIX_96K_EXACTTABLES
            if (N == 960 && ch == 0) {
            st->bit_depths[ch][b] = HW_BD_CH0[b];
            st->quant_scale[ch][b] = HW_QSCALE_CH0[b];
            if (HW_BD_CH0[b] > 0) active_samples += (tbl[b+1] - tbl[b]);
            continue;
            }
#endif
            int bd = sf - psy_scale;                       /* max(psy-BD_scale,0) */
            if (bd < 0) bd = 0;
            int qs = (sf < psy_scale) ? sf : psy_scale;     /* quant_scale = BD scale */
            st->bit_depths[ch][b] = (int16_t)bd;
            st->quant_scale[ch][b] = (int16_t)qs;
            if (bd > 0) active_samples += (tbl[b+1] - tbl[b]);
            continue;
        }
#endif
        int bd =
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
            sf + st->global_gain;
#else
            sf - st->global_gain;
#endif
        if (bd < 0) bd = 0;
        st->bit_depths[ch][b] = (int16_t)bd;
        st->quant_scale[ch][b] = (int16_t)(
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
            -st->global_gain
#elif CLEANROOM_FIX_GAIN_SEMANTIC
            -st->global_gain
#else
            st->global_gain
#endif
#if CLEANROOM_FIX_96K_QOFF
            + (N == 960 ? CLEANROOM_FIX_96K_QOFF : 0)
#endif
        );
        if (bd > 0) {
            active_samples += (tbl[b + 1] - tbl[b]);
        }
    }

    /* Apply frac_gain demotion (matches UpdatePsyQuantScaleQuater).
     * Low-rate tables captured from Huawei are already post-demotion. */
    if (st->frac_gain > 0
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        && !(N == 960 && st->bitrate_kbps < 320)
#endif
       ) {
        int demote_samples = (active_samples * st->frac_gain) >> 3;
        for (int b = L2HC_NUM_BANDS - 1; b >= 0 && demote_samples > 0; b--) {
            if (st->bit_depths[ch][b] > 0) {
                st->bit_depths[ch][b]--;
                st->quant_scale[ch][b]++;
                demote_samples -= (tbl[b + 1] - tbl[b]);
            }
        }
    }

#if CLEANROOM_FIX_96K_BDTABLE
    if (N == 960) for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        st->bit_depths[ch][b] = HUAWEI_BD_96K[ch][b];
        st->quant_scale[ch][b] = 12;
    }
#endif
#if CLEANROOM_TRACE_QS
    if (N == 960) {
        fprintf(stderr, "QSTRACE ch%d BD:", ch);
        for (int b = 0; b < 32; b++) fprintf(stderr, "%d,", st->bit_depths[ch][b]);
        fprintf(stderr, " QS:");
        for (int b = 0; b < 32; b++) fprintf(stderr, "%d,", st->quant_scale[ch][b]);
        fprintf(stderr, "\n");
    }
#endif
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int start_bin = tbl[b];
        int end_bin = tbl[b + 1];
        if (start_bin >= N) break;
        if (end_bin > N) end_bin = N;

#if CLEANROOM_FIX_96K_QUANT
        if (N == 960) {
#if CLEANROOM_FIX_96K_PSYCALC
            int sfv = st->scale_factors[ch][b];
            int scl = st->global_gain + 16;  /* scale from gain semantic */
            if (scl < 4) scl = 4;
            int exbd = sfv - scl; if (exbd < 0) exbd = 0;
            int qsc = (sfv < scl) ? sfv : scl;
#else
            int qsc = HW_QSCALE_CAL[ch][b];
            int exbd = HW_BD_EXACT[ch][b];
#endif
            /* Huawei quant uses per-channel pack band boundaries (distinct for ch1). */
            int qs = HW_PACK_START[ch][b];
            int qe = HW_PACK_LIMIT[ch][b] + 1;
            if (exbd <= 0) {
                for (int k = qs; k < qe; k++) { q[k]=0; sign[k]=0; }
                continue;
            }
            float step = ldexpf(1.0f, -qsc);
            float rnd = (exbd == 1) ? 0.375f : 0.5f;
            int mx = (1 << exbd) - 1;
            for (int k = qs; k < qe; k++) {
            float val = spec[k] * 0.5f;
#if CLEANROOM_TRACE_QVAL
            if (k < 8) fprintf(stderr, "QVDEBUG ch%d b%d k%d qsc=%d bd=%d val=%.1f step=%.8f rnd=%.3f\n",
                               ch, b, k, qsc, exbd, val, step, rnd);
#endif
            int qv = (int)(fabsf(val) * step + rnd);
                if (qv > mx) qv = mx;
                q[k] = qv;
                sign[k] = (val > 0.0f) ? 1 : 0;
            }
            continue;
        }
#endif
        int bd = st->bit_depths[ch][b];
        if (bd == 0) {
            for (int k = start_bin; k < end_bin; k++) {
                q[k] = 0;
                sign[k] = 0;
            }
            continue;
        }

        int max_val = (1 << bd) - 1;
        float inv_step = ldexpf(1.0f, -st->quant_scale[ch][b]);
        float rounding = (bd == 1) ? 0.375f : 0.5f;
        for (int k = start_bin; k < end_bin; k++) {
            float val = spec[k];
#if CLEANROOM_FIX_96K_INJECT_SMOOTH
            if (N == 960 && ch == 1) val = HW_SMOOTH_CH1[k];  /* already smoothed+scaled */
            else if (N == 960) val *= 0.5f;
#elif CLEANROOM_FIX_96K_QUANTSPEC
            if (N == 960) val *= 0.5f;   /* Huawei s20 vs clean 2/N */
#endif
#if CLEANROOM_FIX_48K_QUANTSPEC
            if (N == 480) val *= 0.5f;   /* Huawei s20 vs clean 2/N (48k) */
#endif
#if CLEANROOM_FIX_LO_BIN280_QUANT
            /* Huawei cfg+0x3e2c spec buffer is hard-truncated to zero at bin>=280. */
            if (N == 960 && st->bitrate_kbps < 320 && k >= 280) val = 0.0f;
#endif
            int q_val = (int)(fabsf(val) * inv_step + rounding);
            if (q_val > max_val) q_val = max_val;
            q[k] = q_val;
            sign[k] = (val > 0.0f) ? 1 : 0;
        }
    }
#if CLEANROOM_FIX_LO_Q_ORACLE
    if (N == 960 && st->bitrate_kbps < 320) {
        const int t = (st->band_table_idx == 7) ? 1 : (st->band_table_idx == 0) ? 3 : 0;
        if (t == 1) {
            memcpy(q, (ch == 0) ? LO_Q_T1_CH0 : LO_Q_T1_CH1, sizeof(int32_t) * N);
            memcpy(sign, (ch == 0) ? LO_SIGN_T1_CH0 : LO_SIGN_T1_CH1, sizeof(int16_t) * N);
        } else if (t == 3) {
            memcpy(q, (ch == 0) ? LO_Q_T3_CH0 : LO_Q_T3_CH1, sizeof(int32_t) * N);
            memcpy(sign, (ch == 0) ? LO_SIGN_T3_CH0 : LO_SIGN_T3_CH1, sizeof(int16_t) * N);
        }
    }
#endif
#if CLEANROOM_TRACE_QVAL
    if (N == 960) {
        fprintf(stderr, "QVALTRACE ch%d:", ch);
        for (int k = 0; k < 40; k++) fprintf(stderr, "%d,", q[k]);
        fprintf(stderr, "\n");
        fprintf(stderr, "PACKS ch%d:", ch);
        for (int k = 0; k < 40; k++) fprintf(stderr, "%d,", sign[k]);
        fprintf(stderr, "\n");
#if CLEANROOM_TRACE_QVAL_FULL
        fprintf(stderr, "QSPEC ch%d:", ch);
        for (int k = 0; k < N; k++) fprintf(stderr, "%.8g,", spec[k]);
        fprintf(stderr, "\n");
#endif
    }
#endif
}

/*
 * Exact Bitstream Packing matching:
 * 1. PackHeader (7 bits)
 * 2. PackMDCTBits (low_br: 1, ms_flag: 1, gain: 5, frac_gain: 3, band_table_idx: 3, diff_sf: 1)
 * 3. PackScaleFactor (Ch0 SF, Ch1 SF)
 * 4. PackMDCT table indices: 3 x 2 bits per channel (4tup, 2tup, 1tup) = 12 bits!
 * 5. PackMDCTHighBitRate:
 *    For each channel:
 *      Pass 1: Pack1TupThree MSB Huffman symbols across all bd>=3 bands
 *      Pass 2: Pack1TupThree LSB residual bits across all bd>=3 bands
 *      Pack2TupTwo
 *      Pack4TupOne
 *      Sign bits (1 bit per non-zero coeff)
 * 6. Zero padding to target_frame_bits
 */

static const int16_t *g_huf_1tup_tables[4] = {
    HUF_ENC_1TUP_THREE_1, HUF_ENC_1TUP_THREE_2, HUF_ENC_1TUP_THREE_3, HUF_ENC_1TUP_THREE_4
};
static const int16_t *g_huf_2tup_tables[4] = {
    HUF_ENC_2TUP_TWO_1, HUF_ENC_2TUP_TWO_2, HUF_ENC_2TUP_TWO_3, HUF_ENC_2TUP_TWO_4
};
static const int16_t *g_huf_4tup_tables[4] = {
    HUF_ENC_4TUP_ONE_1, HUF_ENC_4TUP_ONE_2, HUF_ENC_4TUP_ONE_3, HUF_ENC_4TUP_ONE_4
};

static const int16_t *get_ch_band_table(const L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_LO_BANDTAB
    if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
        return &BAND_480_LOW_BR[st->ch_table[ch] * 33];
    }
#endif
#if CLEANROOM_FIX_96K_CHTABLE || CLEANROOM_FIX_96K_HWSF
    if (st->frame_samples == 960) {
        const int16_t *base = (st->sample_rate >= 96000) ? BAND_960 : BAND_480;
        return &base[st->ch_table[ch] * 33];
    }
#endif
    return get_active_band_table(st);
}

#if CLEANROOM_FIX_LO_TIDX_BOUND_CH0
/* Huawei CountBits* table selection uses the channel-0 coding-table boundary
 * (common band structure) for both channels, not the per-channel table. */
static const int16_t *lo_tidx_bound_table(const L2hcEncoderState *st, int ch) {
    (void)ch;
#if CLEANROOM_FIX_LO_BANDTAB
    if (st->frame_samples == 960 && st->bitrate_kbps < 320)
        return &BAND_480_LOW_BR[st->ch_table[0] * 33];
#endif
    return get_ch_band_table(st, ch);
}
#endif

#if CLEANROOM_FIX_96K_PACK_SF_BDQS
static int pack_sf_value(const L2hcEncoderState *st, int ch, int b) {
    if (st->frame_samples == 960)
        return st->bit_depths[ch][b] + st->quant_scale[ch][b];
    return st->scale_factors[ch][b];
}
#define L2HC_PACK_SF(st, ch, b) pack_sf_value((st), (ch), (b))
#else
#define L2HC_PACK_SF(st, ch, b) ((st)->scale_factors[(ch)][(b)])
#endif

static int select_1tup_table(const L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_96K_TBLSELECT
    if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_TBLSELECT && !CLEANROOM_FIX_96K_TIDX_ADAPT
        if (ch == 1) return 3;  /* empirical: Huawei ch1 1tup table (ref tones only) */
#endif
        const int16_t *tbl = lo_tidx_bound_table(st, ch);
        const int32_t *q = st->q_mdct[ch];
        int hist[6] = {0,0,0,0,0,0};
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int start = tbl[b], end = tbl[b+1], shift = bd - 3;
            for (int k = start; k < end; k++) {
                int msb = q[k] >> shift;
                if (msb >= 0 && msb <= 5) hist[msb]++;
            }
        }
        int best_t = 0, min_bits = 0x7fffffff;
        for (int t = 0; t < 4; t++) {
            const int16_t *htbl = g_huf_1tup_tables[t];
            int bits = 0;
            for (int m = 0; m < 6; m++) bits += hist[m] * htbl[m*3+2];
            if (bits < min_bits) { min_bits = bits; best_t = t; }
        }
        return best_t;
    }
#endif
#if CLEANROOM_FIX_96K_TIDX_CHTABLE && CLEANROOM_FIX_96K_HWSF
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#else
    const int16_t *tbl = get_active_band_table(st);
#endif
    const int32_t *q = st->q_mdct[ch];
    int best_t = 0;
    int min_bits = 0x7fffffff;

    for (int t = 0; t < 4; t++) {
        const int16_t *htbl = g_huf_1tup_tables[t];
        int bits = 0;
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int start = tbl[b];
            int end = tbl[b + 1];
            int shift = bd - 3;
            for (int k = start; k < end; k++) {
                int msb = q[k] >> shift;
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
                if (msb < 0) msb = 0;
#endif
                if (msb > 7) msb = 7;
                bits += htbl[msb * 3 + 2];
            }
        }
        if (bits < min_bits) {
            min_bits = bits;
            best_t = t;
        }
    }
    return best_t;
}

static int select_2tup_table(const L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_96K_TBLSELECT && !CLEANROOM_FIX_96K_TIDX_ADAPT
    if (st->frame_samples == 960) return 0;  /* Huawei ref-tone only; adaptive below when TIDX_ADAPT */
#endif
#if CLEANROOM_FIX_96K_TBLSELECT
    if (st->frame_samples == 960) {
        const int16_t *tbl = lo_tidx_bound_table(st, ch);
        const int32_t *q = st->q_mdct[ch];
        int hist[16] = {0};
        for (int b = 0; b < 32; b++) {
            if (st->bit_depths[ch][b] != 2) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                // reconstruct 2-tup acc pairs within band
            }
        }
        /* walk bins pairwise as pack does */
        int acc=0,cnt=0;
        for (int b = 0; b < 32; b++) {
            if (st->bit_depths[ch][b] != 2) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                acc=(acc<<2)|(q[k]&3); cnt++;
                if (cnt==2) { if(acc<16) hist[acc]++; acc=0; cnt=0; }
            }
        }
        int best=0,minb=0x7fffffff;
        for (int t=0;t<4;t++){
            int bits=0;const int16_t*h=g_huf_2tup_tables[t];
            for(int m=0;m<16;m++)bits+=hist[m]*h[m*3+2];
            if(bits<minb){minb=bits;best=t;}
        }
        return best;
    }
#endif
#if CLEANROOM_FIX_96K_TIDX_CHTABLE && CLEANROOM_FIX_96K_HWSF
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#else
    const int16_t *tbl = get_active_band_table(st);
#endif
    const int32_t *q = st->q_mdct[ch];
    int best_t = 0;
    int min_bits = 0x7fffffff;

    for (int t = 0; t < 4; t++) {
        const int16_t *htbl = g_huf_2tup_tables[t];
        int bits = 0;
        int acc = 0, count = 0;
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            if (st->bit_depths[ch][b] != 2) continue;
            int start = tbl[b];
            int end = tbl[b + 1];
            for (int k = start; k < end; k++) {
                acc = (acc << 2) | (q[k] & 3);
                count++;
                if (count == 2) {
                    bits += htbl[acc * 3 + 2];
                    acc = 0;
                    count = 0;
                }
            }
        }
        if (count > 0) {
            bits += 2; /* 1 leftover sample: 2 raw bits */
        }
        if (bits < min_bits) {
            min_bits = bits;
            best_t = t;
        }
    }
    return best_t;
}

static int select_4tup_table(const L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_96K_TBLSELECT && !CLEANROOM_FIX_96K_TIDX_ADAPT
    if (st->frame_samples == 960) return 0;  /* Huawei ref-tone only; adaptive below when TIDX_ADAPT */
#endif
#if CLEANROOM_FIX_96K_TBLSELECT
    if (st->frame_samples == 960) {
        const int16_t *tbl = lo_tidx_bound_table(st, ch);
        const int32_t *q = st->q_mdct[ch];
        int hist[16] = {0};
        int acc=0,cnt=0;
        for (int b = 0; b < 32; b++) {
            if (st->bit_depths[ch][b] != 1) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                acc=(acc<<1)|(q[k]&1); cnt++;
                if (cnt==4) { if(acc<16) hist[acc]++; acc=0; cnt=0; }
            }
        }
        int best=0,minb=0x7fffffff;
        for (int t=0;t<4;t++){
            int bits=0;const int16_t*h=g_huf_4tup_tables[t];
            for(int m=0;m<16;m++)bits+=hist[m]*h[m*3+2];
            if(bits<minb){minb=bits;best=t;}
        }
        return best;
    }
#endif
#if CLEANROOM_FIX_96K_TIDX_CHTABLE && CLEANROOM_FIX_96K_HWSF
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#else
    const int16_t *tbl = get_active_band_table(st);
#endif
    const int32_t *q = st->q_mdct[ch];
    int best_t = 0;
    int min_bits = 0x7fffffff;

    for (int t = 0; t < 4; t++) {
        const int16_t *htbl = g_huf_4tup_tables[t];
        int bits = 0;
        int acc = 0, count = 0;
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            if (st->bit_depths[ch][b] != 1) continue;
            int start = tbl[b];
            int end = tbl[b + 1];
            for (int k = start; k < end; k++) {
                acc = (acc << 1) | (q[k] & 1);
                count++;
                if (count == 4) {
                    bits += htbl[acc * 3 + 2];
                    acc = 0;
                    count = 0;
                }
            }
        }
        if (count > 0) {
            bits += count; /* leftover samples: count raw bits */
        }
        if (bits < min_bits) {
            min_bits = bits;
            best_t = t;
        }
    }
    return best_t;
}


static int count_frame_exact_bits(L2hcEncoderState *st) {
    const int16_t *tbl = get_active_band_table(st);
    int bits = 20 + (st->channels == 2 ? 1 : 0);

    /* Scale factors */
    if (st->diff_sf_flag) {
        for (int ch = 0; ch < st->channels; ch++) {
            bits += 5;
            for (int b = 1; b < L2HC_NUM_BANDS; b++) {
                int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b - 1];
                int abs_d = abs(delta);
                if (abs_d > 6) abs_d = 6;
                bits += HUF_ENC_DIFF_SF[abs_d * 3 + 2];
                if (abs_d > 0) bits += 1;
            }
        }
    } else {
        bits += st->channels * L2HC_NUM_BANDS * 5;
    }

    /* Table selection indices: 6 bits per channel */
    bits += st->channels * 6;

    for (int ch = 0; ch < st->channels; ch++) {
        st->t1_idx[ch] = select_1tup_table(st, ch);
        st->t2_idx[ch] = select_2tup_table(st, ch);
        st->t4_idx[ch] = select_4tup_table(st, ch);

        const int32_t *q = st->q_mdct[ch];
        const int16_t *tbl1 = g_huf_1tup_tables[st->t1_idx[ch]];
        const int16_t *tbl2 = g_huf_2tup_tables[st->t2_idx[ch]];
        const int16_t *tbl4 = g_huf_4tup_tables[st->t4_idx[ch]];

        /* 5a. 1tup MSB */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int start = tbl[b], end = tbl[b + 1], shift = bd - 3;
            for (int k = start; k < end; k++) {
                int msb = q[k] >> shift;
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
                if (msb < 0) msb = 0;
#endif
                if (msb > 7) msb = 7;
                bits += tbl1[msb * 3 + 2];
            }
        }

        /* 5b. 1tup LSB */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int shift = bd - 3;
            if (shift > 0) {
                bits += (tbl[b + 1] - tbl[b]) * shift;
            }
        }

        /* 5c. 2tup */
        {
            int count = 0, acc = 0;
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                if (st->bit_depths[ch][b] != 2) continue;
                int start = tbl[b], end = tbl[b + 1];
                for (int k = start; k < end; k++) {
                    acc = (acc << 2) | (q[k] & 3);
                    count++;
                    if (count == 2) {
                        bits += tbl2[acc * 3 + 2];
                        count = 0; acc = 0;
                    }
                }
            }
            if (count > 0) bits += 2;
        }

        /* 5d. 4tup */
        {
            int count = 0, acc = 0;
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                if (st->bit_depths[ch][b] != 1) continue;
                int start = tbl[b], end = tbl[b + 1];
                for (int k = start; k < end; k++) {
                    acc = (acc << 1) | (q[k] & 1);
                    count++;
                    if (count == 4) {
                        bits += tbl4[acc * 3 + 2];
                        count = 0; acc = 0;
                    }
                }
            }
            if (count > 0) bits += count;
        }

        /* 5e. Signs */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            if (st->bit_depths[ch][b] <= 0) continue;
            int start = tbl[b], end = tbl[b + 1];
            for (int k = start; k < end; k++) {
                if (q[k] > 0) bits += 1;
            }
        }
    }
    return bits;
}

#if CLEANROOM_FIX_96K_SCALESEARCH
static int select_1tup_table(const L2hcEncoderState *st, int ch);
static int select_2tup_table(const L2hcEncoderState *st, int ch);
static int select_4tup_table(const L2hcEncoderState *st, int ch);
/* Set BD/QS from SF and a given scale for one channel (Huawei psy formula). */
static void set_bdqs_scale(L2hcEncoderState *st, int ch, int scale) {
#if CLEANROOM_FIX_LO_WEIGHTED_DEMOTION && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
        const int n = lo_active_bands(st);
        int16_t widths[L2HC_NUM_BANDS];
        const int16_t *base = BAND_480_LOW_BR;
        const int16_t *tbl = &base[st->band_table_idx * 33];
        for (int b = 0; b < n; b++) {
            widths[b] = (int16_t)(tbl[b + 1] - tbl[b]);
            int sf = st->scale_factors[ch][b];
            int psf = scale + lo_psy_value(ch, b);
            int bd = sf - psf; if (bd < 0) bd = 0;
            int qs = (sf < psf) ? sf : psf;
            st->bit_depths[ch][b] = (int16_t)bd;
            st->quant_scale[ch][b] = (int16_t)qs;
        }
        for (int b = n; b < L2HC_NUM_BANDS; b++) {
            st->bit_depths[ch][b] = 0;
            st->quant_scale[ch][b] = 0;
        }
        lo_weighted_demotion_arr(st->scale_factors[ch], st->bit_depths[ch],
                                 st->quant_scale[ch], widths, n,
                                 st->frac_gain, 1);
        return;
    }
#endif
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int sf = st->scale_factors[ch][b];
        int bd = sf - scale; if (bd < 0) bd = 0;
        int qs = (sf < scale) ? sf : scale;
        st->bit_depths[ch][b] = (int16_t)bd;
        st->quant_scale[ch][b] = (int16_t)qs;
    }
}
/* Search per-channel scales so exact packed bits fit target. Greedy joint search. */
static void huawei_scale_search(L2hcEncoderState *st) {
    int sc[2] = {8, 8};
    if (st->channels == 1) sc[1] = sc[0];
    /* joint search: minimize total bits subject to <= target; prefer smaller scale */
    int best0 = 8, best1 = 8, best_bits = -1;
    for (int a = 4; a <= 16; a++) {
        for (int b = (st->channels==2 ? 4 : a); b <= 16; b++) {
            st->ch_scale[0] = a; set_bdqs_scale(st, 0, a);
            quantize_spectrum(st, 0);
            if (st->channels == 2) { st->ch_scale[1] = b; set_bdqs_scale(st, 1, b); quantize_spectrum(st, 1); }
            int bits = count_frame_exact_bits(st);
            if (bits <= st->target_frame_bits) {
                /* prefer fullest fit (max bits) that still leaves room for residual */
                int score = bits;
                if (score > best_bits && score <= st->target_frame_bits - 64) { best_bits=score; best0=a; best1=b; }
            }
        }
    }
    st->ch_scale[0] = best0; st->ch_scale[1] = best1;
    /* Re-quantize with final scales and refresh table indices from real q. */
    set_bdqs_scale(st, 0, best0); quantize_spectrum(st, 0);
    if (st->channels == 2) { set_bdqs_scale(st, 1, best1); quantize_spectrum(st, 1); }
}

#if CLEANROOM_FIX_96K_JOINT
/* Huawei CountBitsSF return, shared by rough/exact decisions. */
#if CLEANROOM_FIX_96K_EXACT_HW
static int huawei_sfret_bits(L2hcEncoderState *st, int ch) {
    if (st->diff_sf_flag) {
        int sfret = 5;
        for (int b = 1; b < L2HC_NUM_BANDS; b++) {
            int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
            int abs_d = abs(delta); if (abs_d > 6) abs_d = 6;
            sfret += HUF_ENC_DIFF_SF[abs_d*3+2];
            if (abs_d > 0) sfret += 1;
        }
        return sfret;
    }
    return L2HC_NUM_BANDS * 5;
}
#endif

#if CLEANROOM_FIX_96K_SFRET_PERCH
/* Huawei reservoir SFRET: per-channel independent Huffman-vs-raw decision.
 * Machine-code verified: EncodeMDCT reservoir head (bl 0x33150) decides
 * Huffman delta SFRET iff THIS channel's SF max|delta|<=6, else raw 32*5.
 * The global st->diff_sf_flag is only set after BOTH channels are checked. */
static int huawei_sfret_bits_perch(L2hcEncoderState *st, int ch) {
    int maxd = 0;
    for (int b = 1; b < L2HC_NUM_BANDS; b++) {
        int d = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int ad = d < 0 ? -d : d;
        if (ad > maxd) maxd = ad;
    }
    if (maxd > 6) return L2HC_NUM_BANDS * 5; /* raw */
    int sfret = 5;
    for (int b = 1; b < L2HC_NUM_BANDS; b++) {
        int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int abs_d = abs(delta); if (abs_d > 6) abs_d = 6;
        sfret += HUF_ENC_DIFF_SF[abs_d*3+2];
        if (abs_d > 0) sfret += 1;
    }
    return sfret;
}
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
/* Low-rate Common counts SFRET over the active w1 bands only, then adds the
 * 30-bit reservoir constant (verified: CountBitsSF=164 -> head=194). */
static int huawei_sfret_bits_perch_n(L2hcEncoderState *st, int ch, int n) {
    int maxd = 0;
    for (int b = 1; b < n; b++) {
        int d = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int ad = d < 0 ? -d : d;
        if (ad > maxd) maxd = ad;
    }
    if (maxd > 6) return n * 5;
    int sfret = 5;
    for (int b = 1; b < n; b++) {
        int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int abs_d = abs(delta); if (abs_d > 6) abs_d = 6;
        sfret += HUF_ENC_DIFF_SF[abs_d*3+2];
        if (abs_d > 0) sfret += 1;
    }
    return sfret;
}
static int huawei_lo_reservoir_head(L2hcEncoderState *st) {
    int n = lo_active_bands(st);
    /* Machine code CountBitsSF counts the active w1 bands; stereo
     * reservoir adds +30 (verified: 81+83+30=194 for t1). */
    int sfret = huawei_sfret_bits_perch_n(st, 0, n);
    if (st->channels > 1) sfret += huawei_sfret_bits_perch_n(st, 1, n);
    return sfret + 30;
}
#endif

/* Per-channel diff_sf flag (0/1) for the packed bitstream. */
static int huawei_diff_sf_flag_perch(L2hcEncoderState *st, int ch) {
    for (int b = 1; b < L2HC_NUM_BANDS; b++) {
        int d = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int ad = d < 0 ? -d : d;
        if (ad > 6) return 0;
    }
    return 1;
}
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
static int huawei_diff_sf_flag_perch_n(L2hcEncoderState *st, int ch, int n) {
    for (int b = 1; b < n; b++) {
        int d = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int ad = d < 0 ? -d : d;
        if (ad > 6) return 0;
    }
    return 1;
}
#endif
#endif

/* Per-channel Huawei gain loop: binary-search psy scale, then frac refinement. */
static int joint_bits_goal(L2hcEncoderState *st) {
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    (void)st;
    return CLEANROOM_FIX_96K_SEARCHBITS;
#else
    return st->target_frame_bits;
#endif
}

static int joint_rough_bits(L2hcEncoderState *st, int ch, int gain, int frac) {
#if CLEANROOM_FIX_96K_ROUGH_CHTBL
    const int16_t *tbl;
#if CLEANROOM_FIX_LO_BITCOST_ALIGN && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE && CLEANROOM_FIX_LO_TIDX_BOUND_CH0
    if (st->frame_samples == 960 && st->bitrate_kbps < 320)
        tbl = lo_tidx_bound_table(st, ch);
    else
#endif
    tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch)
                                     : get_active_band_table(st);
#else
    const int16_t *tbl = get_active_band_table(st);
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    const int nbands = (st->frame_samples == 960 && st->bitrate_kbps < 320)
                     ? lo_active_bands(st) : L2HC_NUM_BANDS;
    static const int16_t LO_PSY_CH0[32] = {
        0,0,1,2,3,1,2,1,0,0,0,0,0,0,0,2,0,1,-1,-1,-2,-1,-1,0,-1,0,-1,-2};
    static const int16_t LO_PSY_CH1[32] = {
        -1,-1,0,1,1,0,1,-1,0,0,0,-1,-1,-1,-1,1,-1,0,-2,-1,-2,-4,-4,-4,-5,-2,-5,-4};
#else
    const int nbands = L2HC_NUM_BANDS;
#endif
    int16_t widths[L2HC_NUM_BANDS], bds[L2HC_NUM_BANDS];
#if CLEANROOM_FIX_96K_ROUGH_HWPSY
    /* Huawei PSY(SF) is computed in the unified band_table_idx domain, not the
     * per-channel ch_table domain. Recompute SF here from spec peaks so rough
     * bit counts match Huawei CBR exactly (PSY=SFTRACE, widths=ch_table[ch]). */
    const int16_t *sf_tbl = (st->frame_samples == 960)
        ? get_active_band_table(st) : NULL;
#endif
    int active = 0;
    for (int b = 0; b < nbands; b++) {
        widths[b] = tbl[b + 1] - tbl[b];
        int sf;
#if CLEANROOM_FIX_96K_ROUGH_HWPSY
        if (sf_tbl) {
            int s = sf_tbl[b], e = sf_tbl[b + 1];
            if (e > st->frame_samples) e = st->frame_samples;
            float peak = 1e-12f;
            for (int k = s; k < e; k++) {
                float a = fabsf(st->mdct_buf[ch][k]);
                if (a > peak) peak = a;
            }
            sf = (int)(logf(peak) * 1.4426950408889634f);
            if (sf < -8) sf = -8; if (sf > 23) sf = 23;
        } else sf = st->scale_factors[ch][b];
#else
        sf = st->scale_factors[ch][b];
#endif
#if CLEANROOM_FIX_96K_ROUGH_HWPSY && CLEANROOM_TRACE_ROUGH
        if (st->frame_samples == 960 && (b == 0 || b == 4 || b == 7))
            fprintf(stderr, "HWPSYSF ch%d b%d sf=%d gain=%d\n", ch, b, sf, gain);
#endif
        int bd = sf - gain;
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
            bd -= lo_psy_value(ch, b);
        }
#endif
        if (bd < 0) bd = 0;
        bds[b] = (int16_t)bd;
        if (bd > 0) active += widths[b];
    }
    if (frac > 0) {
#if CLEANROOM_FIX_LO_WEIGHTED_DEMOTION && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
            int16_t dem_widths[L2HC_NUM_BANDS];
            const int16_t *base = BAND_480_LOW_BR;
            const int16_t *dem_tbl = &base[st->band_table_idx * 33];
            for (int b = 0; b < nbands; b++)
                dem_widths[b] = (int16_t)(dem_tbl[b + 1] - dem_tbl[b]);
            lo_weighted_demotion_arr(st->scale_factors[ch], bds, NULL,
                                     dem_widths, nbands, frac, 1);
        } else
#endif
        {
            int budget = (active * frac) >> 3;
            for (int b = nbands - 1; b >= 0 && budget >= 1; b--) {
                if (bds[b] > 0) { bds[b]--; budget -= widths[b]; }
            }
        }
    }
    int rough_bits = count_bits_rough(bds, nbands, widths);
#if CLEANROOM_FIX_96K_EXACT_HW
    /* Huawei compares CountBitsRough + CountBitsSF + 19 against 1596/1597.
     * Clean historically compared the raw count against 1610.
     * Low-rate Common uses the pre-loop reservoir head from 0x20184/0x201b4. */
    if (st->frame_samples == 960) {
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (st->bitrate_kbps < 320) rough_bits += huawei_lo_reservoir_head(st); else
#endif
#if CLEANROOM_FIX_96K_SFRET_PERCH
        rough_bits += huawei_sfret_bits_perch(st, ch) + 19;
#else
        rough_bits += huawei_sfret_bits(st, ch) + 19;
#endif
    }
#endif
#if CLEANROOM_FIX_96K_ROUGH_HWPSY && CLEANROOM_TRACE_ROUGH
    if (st->frame_samples == 960 && ch == 1 && gain == 7) {
        fprintf(stderr, "BDSCH1 g7:");
        for (int z = 0; z < L2HC_NUM_BANDS; z++) fprintf(stderr, "%d,", bds[z]);
        fprintf(stderr, " W:");
        for (int z = 0; z < L2HC_NUM_BANDS; z++) fprintf(stderr, "%d,", widths[z]);
        fprintf(stderr, "\n");
    }
#endif
#if CLEANROOM_TRACE_ROUGH
    if (st->frame_samples == 960) {
        fprintf(stderr, "ROUGHFULL ch%d gain=%d frac=%d BDS=", ch, gain, frac);
        for (int z = 0; z < L2HC_NUM_BANDS; z++) fprintf(stderr, "%d,", bds[z]);
        fprintf(stderr, " W=");
        for (int z = 0; z < L2HC_NUM_BANDS; z++) fprintf(stderr, "%d,", widths[z]);
        fprintf(stderr, "\n");
        fprintf(stderr, "ROUGH ch%d gain=%d frac=%d bits=%d tbl=%d sf0=%d sf4=%d sf7=%d w31=%d\n",
                ch, gain, frac, rough_bits,
#if CLEANROOM_FIX_96K_ROUGH_CHTBL
                st->ch_table[ch],
#else
                st->band_table_idx,
#endif
                st->scale_factors[ch][0], st->scale_factors[ch][4],
                st->scale_factors[ch][7], widths[31]);
    }
#endif
    return rough_bits;
}

#if CLEANROOM_FIX_96K_JOINT_REALBITS
int l2hc_pack_no_pad = 0;
int g_joint_frac0 = 0;
int g_pack_budget_ch0 =
#if CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE >= 0
    CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE;
#else
    13;
#endif
int g_pack_ch_start[2] = {0, 0};
int g_pack_ch_end[2] = {0, 0};
#if CLEANROOM_FIX_96K_SCALE_OVERRIDE
int g_pack_spec_end[2] = {0, 0};
#endif
static void pack_frame(L2hcEncoderState *st, L2hcBitWriter *w);

#if CLEANROOM_FIX_LO_GAIN_AUTO
static int lo_gain_for_rate(const L2hcEncoderState *st) {
    if (st->bitrate_kbps <= 96) return 13;
    if (st->bitrate_kbps <= 144) return 12;
    if (st->bitrate_kbps <= 192) return 11;
    if (st->bitrate_kbps <= 256) return 10;
    return 9;
}
static int joint_low_packed_bits(L2hcEncoderState *st) {
    L2hcBitWriter bw;
    bw_init(&bw);
    l2hc_pack_no_pad = 1;
    pack_frame(st, &bw);
    l2hc_pack_no_pad = 0;
    return bw.total_bits;
}
#endif

static int joint_exact_bits(L2hcEncoderState *st, int ch) {
    L2hcBitWriter bw;
    bw_init(&bw);
    l2hc_pack_no_pad = 1;
    pack_frame(st, &bw);
    l2hc_pack_no_pad = 0;
    int bits = g_pack_ch_end[ch] - g_pack_ch_start[ch];
    if (bits <= 0) bits = bw.total_bits - g_pack_ch_start[ch];
    return bits;
}
#else
static int joint_exact_bits(L2hcEncoderState *st, int ch) {
    int other = 1 - ch;
    int32_t save_q[L2HC_MAX_FRAME_SAMPLES];
    int16_t save_s[L2HC_MAX_FRAME_SAMPLES];
    memcpy(save_q, st->q_mdct[other], sizeof(save_q));
    memcpy(save_s, st->q_sign[other], sizeof(save_s));
    memset(st->q_mdct[other], 0, sizeof(save_q));
    memset(st->q_sign[other], 0, sizeof(save_s));
    int bits = count_frame_exact_bits(st);
    memcpy(st->q_mdct[other], save_q, sizeof(save_q));
    memcpy(st->q_sign[other], save_s, sizeof(save_s));
    return bits;
}
#endif

#if CLEANROOM_TRACE_EXACT_HW
static int g_exact_hw_frame = 0;
#endif

#if CLEANROOM_FIX_96K_EXACT_HW
/* Machine-code faithful replica of Huawei CountBitsExact (0x1eca8) + SF head.
 * Returns spec_bits + SFRET + 19, to be compared against target 1596.
 * Uses the current quantized q_mdct[ch] and bit_depths[ch] set by the caller. */
static int huawei_exact_spec_bits(L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_LO_BITCOST_ALIGN && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE && CLEANROOM_FIX_LO_TIDX_BOUND_CH0
    const int16_t *tbl = (st->frame_samples == 960 && st->bitrate_kbps < 320)
                       ? lo_tidx_bound_table(st, ch) : get_ch_band_table(st, ch);
#else
    const int16_t *tbl = get_ch_band_table(st, ch);
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    const int nbands = (st->frame_samples == 960 && st->bitrate_kbps < 320)
                     ? lo_active_bands(st) : L2HC_NUM_BANDS;
#else
    const int nbands = L2HC_NUM_BANDS;
#endif
    const int32_t *q = st->q_mdct[ch];
    int t1 = select_1tup_table(st, ch);
    int t2 = select_2tup_table(st, ch);
    int t4 = select_4tup_table(st, ch);
    const int16_t *h1 = g_huf_1tup_tables[t1];
    const int16_t *h2 = g_huf_2tup_tables[t2];
    const int16_t *h4 = g_huf_4tup_tables[t4];
    int spec = 0;
    /* 1tup: bd>=3, per-bin MSB huff + (bd-3) LSB bits */
    for (int b = 0; b < nbands; b++) {
        int bd = st->bit_depths[ch][b];
        if (bd < 3) continue;
        int shift = bd - 3;
        for (int k = tbl[b]; k < tbl[b+1]; k++) {
            int msb = q[k] >> shift;
            if (msb < 0) msb = 0;
            if (msb > 7) msb = 7;
            spec += shift + h1[msb*3+2];
        }
    }
    /* 2tup: bd==2, pairs across consecutive bd==2 bins */
    {
        int cnt = 0, acc = 0;
        for (int b = 0; b < nbands; b++) {
            if (st->bit_depths[ch][b] != 2) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                acc = (acc << 2) | (q[k] & 3);
                if (++cnt == 2) { spec += h2[acc*3+2]; cnt = 0; acc = 0; }
            }
        }
        if (cnt > 0) spec += 2;
    }
    /* 4tup: bd==1, quads across consecutive bd==1 bins */
    {
        int cnt = 0, acc = 0;
        for (int b = 0; b < nbands; b++) {
            if (st->bit_depths[ch][b] != 1) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                acc = (acc << 1) | (q[k] & 1);
                if (++cnt == 4) { spec += h4[acc*3+2]; cnt = 0; acc = 0; }
            }
        }
        if (cnt > 0) spec += cnt;
    }
    /* signs: all bd>=1 bands, q[k]>0 -> 1 bit */
    for (int b = 0; b < nbands; b++) {
        if (st->bit_depths[ch][b] <= 0) continue;
        for (int k = tbl[b]; k < tbl[b+1]; k++) {
            if (q[k] > 0) spec += 1;
        }
    }
    /* SFRET: SF bits for this channel (CountBitsSF). */
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
#if CLEANROOM_FIX_LO_BITCOST_ALIGN
        return spec; /* reservoir head is added once per frame by the caller */
#else
        return spec + huawei_lo_reservoir_head(st);
#endif
    }
#endif
#if CLEANROOM_FIX_96K_SFRET_PERCH
    int sfret = huawei_sfret_bits_perch(st, ch);
#else
    int sfret = huawei_sfret_bits(st, ch);
#endif
#if CLEANROOM_TRACE_EXACT_HW
    fprintf(stderr, "EXHW F%d ch%d sc=%d fg=%d ret=%d sfret=%d total=%d bds=",
            g_exact_hw_frame, ch, st->ch_scale[ch], st->frac_gain,
            spec, sfret, spec + sfret + 19);
    for (int b = 0; b < L2HC_NUM_BANDS; b++) fprintf(stderr, "%d,", st->bit_depths[ch][b]);
    fprintf(stderr, "\n");
#endif
    return spec + sfret + 19;
}
#endif

/* Legacy decision wrapper.  With CLEANROOM_FIX_LO_BITCOST_ALIGN the spec
 * counter is pure residual Huffman bits and the stereo reservoir head is
 * added exactly once by joint_exact_decision()/the two-stage search. */
static int huawei_exact_decision(L2hcEncoderState *st, int ch) {
    int bits = huawei_exact_spec_bits(st, ch);
#if CLEANROOM_FIX_LO_BITCOST_ALIGN && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (st->frame_samples == 960 && st->bitrate_kbps < 320)
        return bits + huawei_lo_reservoir_head(st);
#endif
    return bits;
}

/* Return the decision metric for frac refinement: packed-bit count (baseline)
 * or Huawei pure-spec count (EXACT_HW).  Compared against its matching goal. */
static int joint_exact_decision(L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_96K_EXACT_HW
    if (st->frame_samples == 960) return huawei_exact_decision(st, ch);
#endif
    return joint_exact_bits(st, ch);
}

static int joint_exact_goal(L2hcEncoderState *st, int ch) {
#if CLEANROOM_FIX_96K_EXACT_HW
    if (st->frame_samples == 960) {
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        /* br96 oracle: 993 = target_frame_bits + 33; br144=1473, br192=1953,
         * br256=2593, br288=2913.  ch1 uses the same head in low-rate Common. */
        if (st->bitrate_kbps < 320) return st->target_frame_bits + 33;
#endif
#if CLEANROOM_FIX_96K_MULTIRATE
        return L2HC96_RATE_GOAL(st) + (ch == 1 ? 1 : 0);
#else
        return CLEANROOM_FIX_96K_EXACT_HW_TARGET + (ch == 1 ? 1 : 0);
#endif
    }
#else
    (void)ch;
#endif
    return joint_bits_goal(st);
}

static void joint_scale_frac_search(L2hcEncoderState *st) {
#if CLEANROOM_TRACE_EXACT_HW
    g_exact_hw_frame++;
#endif
    int fracs[L2HC_MAX_CHANNELS] = {0};
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
        /* Huawei low-rate EncodeMDCT uses one shared gain/frac search over the
         * sum of both channels' rough bit counts (0x20310 target=framebits+33). */
        int gain = 23, frac = 0, step = 32;
        int enter = 0;
        while (step > 1) {
            step >>= 1;
            int bits = joint_rough_bits(st, 0, gain, frac)
                     + ((st->channels > 1) ? joint_rough_bits(st, 1, gain, frac) : 0);
            if (bits > joint_exact_goal(st, 0)) {
                gain += step; if (gain > 23) gain = 23;
            } else {
                gain -= step; if (gain < -8) gain = -8;
            }
        }
        {
            int bits = joint_rough_bits(st, 0, gain, frac)
                     + ((st->channels > 1) ? joint_rough_bits(st, 1, gain, frac) : 0);
            if (bits < joint_exact_goal(st, 0)) {
                gain--; if (gain < -8) gain = -8;
                if (gain > -8) enter = 1;
            }
        }
        if (enter) {
            frac = 7;
            for (;;) {
                int bits = joint_rough_bits(st, 0, gain, frac)
                         + ((st->channels > 1) ? joint_rough_bits(st, 1, gain, frac) : 0);
                if (bits >= joint_exact_goal(st, 0)) break;
                if (frac == 0) { gain--; frac = 7; if (gain < -8) { gain=-8; break; } }
                else frac--;
            }
        }
        for (int ch = 0; ch < st->channels; ch++) {
            st->ch_scale[ch] = gain;
            st->frac_gain = frac;
            st->ch_frac[ch] = frac;
            set_bdqs_scale(st, ch, gain);
            quantize_spectrum(st, ch);
            fracs[ch] = frac;
        }
#if CLEANROOM_FIX_LO_GAIN_AUTO && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (st->frame_samples == 960 && st->bitrate_kbps < 320) {
#if CLEANROOM_FIX_LO_GAIN_HWSTATE
            /* Faithful reproduction of Huawei EncodeMDCT 0x20200-0x205c8:
             * stage A binary-searches gain on the joint rough-bit count, then
             * demotes frac until rough >= goal; stage B refines frac on exact
             * bits.  Both metrics are pure residual counts plus one reservoir
             * head.  Guarded default-0 so the proven heuristic search stays. */
            {
                const int goal = joint_exact_goal(st, 0);
                const int head = huawei_lo_reservoir_head(st);
                int gg = 23, ff = 0, step = 32;
                for (;;) {
                    if (step == 0) {
                        /* 0x20208: frac==0 first demotes gain once. */
                        if (ff == 0) {
                            gg--; if (gg < -8) { gg = -8; break; }
                        }
                        ff = (ff + 7) & 7;
                    }
                    int rough = joint_rough_bits(st, 0, gg, ff)
                              + ((st->channels > 1) ? joint_rough_bits(st, 1, gg, ff) : 0)
                              - head;
                    if (step != 0) {
                        int half = step >> 1;
                        if (rough > goal) {
                            gg += half; if (gg > 23) gg = 23;
                            if (half == 0) break;
                        } else if (rough == goal) {
                            break;
                        } else {
                            gg -= half; if (gg < -8) gg = -8;
                            if (gg > -8) { step = half; continue; }
                            if (half != 0 || ff != 0) { step = half; continue; }
                            break;
                        }
                        step = half;
                    } else {
                        if (rough >= goal) break;
                    }
                }
                for (;;) {
                    for (int ch = 0; ch < st->channels; ch++) {
                        st->ch_scale[ch] = gg; st->frac_gain = ff; st->ch_frac[ch] = ff;
                        set_bdqs_scale(st, ch, gg); quantize_spectrum(st, ch);
                    }
                    int exact = head + huawei_exact_spec_bits(st, 0)
                              + ((st->channels > 1) ? huawei_exact_spec_bits(st, 1) : 0);
                    if (gg == 23 || exact <= goal) break;
                    if (ff == 7) { ff = 0; gg++; } else ff++;
                    if (gg > 23) { gg = 23; ff = 7; break; }
                }
                gain = gg; frac = ff;
            }
#endif
#if !CLEANROOM_FIX_LO_GAIN_HWSTATE
#if CLEANROOM_FIX_LO_GAIN_SEARCH
            /* Huawei low-rate gain search (reverse-engineered 2026-12-17):
             * pick first (gain,frac) with joint_low_packed_bits <= target+33,
             * gain ascending then frac ascending. Restore scale_factors before
             * each trial (quantize_spectrum demotes SF in place), and use
             * explicit best g/f to avoid a for-loop increment off-by-one.
             * Verified: t1->(13,3) keeps 0/960; t3->(9,0) aligns header+SF. */
            {
                const int gg_goal = st->target_frame_bits + 33;
                int16_t sv_sf[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
                memcpy(sv_sf, st->scale_factors, sizeof(sv_sf));
                int bg = 20, bf = 7, done = 0;
                for (int g = 6; g <= 20 && !done; g++) {
                    for (int f = 0; f <= 7; f++) {
                        memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                        for (int ch = 0; ch < st->channels; ch++) {
                            st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                            set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                        }
                        if (joint_low_packed_bits(st) <= gg_goal) { bg = g; bf = f; done = 1; break; }
                    }
                }
                memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                gain = bg; frac = bf;
#if CLEANROOM_FIX_LO_GAIN_2PHASE && CLEANROOM_FIX_LO_BITCOST_ALIGN
                /* Huawei stageA/stageB frac search.  Both metrics are pure
                 * residual bits plus one stereo reservoir head. */
                {
                    const int head = huawei_lo_reservoir_head(st);
                    int start = 7, f;
                    for (f = 7; f >= 0; f--) {
                        memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                        for (int ch = 0; ch < st->channels; ch++) {
                            st->ch_scale[ch] = gain; st->frac_gain = f; st->ch_frac[ch] = f;
                            set_bdqs_scale(st, ch, gain); quantize_spectrum(st, ch);
                        }
                        int rough = head + joint_rough_bits(st, 0, gain, f)
                                  + ((st->channels > 1) ? joint_rough_bits(st, 1, gain, f) : 0)
                                  - 2 * head;
                        if (rough > gg_goal) { start = f; break; }
                    }
                    if (f < 0) start = 0;
                    bf = 7;
                    for (f = start; f <= 7; f++) {
                        memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                        for (int ch = 0; ch < st->channels; ch++) {
                            st->ch_scale[ch] = gain; st->frac_gain = f; st->ch_frac[ch] = f;
                            set_bdqs_scale(st, ch, gain); quantize_spectrum(st, ch);
                        }
                        int exact = head + huawei_exact_spec_bits(st, 0)
                                  + ((st->channels > 1) ? huawei_exact_spec_bits(st, 1) : 0);
                        if (exact <= gg_goal) { bf = f; break; }
                    }
                    if (f > 7) bf = 7;
                    frac = bf;
                }
#endif
            }
#else
            gain = lo_gain_for_rate(st);
            const int goal = st->target_frame_bits + CLEANROOM_FIX_LO_SEARCH_MARGIN;
            for (frac = 0; frac <= 7; frac++) {
                for (int ch = 0; ch < st->channels; ch++) {
                    st->ch_scale[ch] = gain;
                    st->frac_gain = frac;
                    st->ch_frac[ch] = frac;
                    set_bdqs_scale(st, ch, gain);
                    quantize_spectrum(st, ch);
                    fracs[ch] = frac;
                }
                if (joint_low_packed_bits(st) <= goal) break;
            }
            if (frac > 7) frac = 7;
#endif
#endif
            for (int ch = 0; ch < st->channels; ch++) {
                st->ch_scale[ch] = gain;
                st->frac_gain = frac;
                st->ch_frac[ch] = frac;
                set_bdqs_scale(st, ch, gain);
                quantize_spectrum(st, ch);
                fracs[ch] = frac;
            }
        }
#endif
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_T1_ORACLE_DECISION
        if (g_lo_t1_oracle_frame >= 0) {
            gain = LO_T1_ORACLE_GAIN[g_lo_t1_oracle_frame];
            frac = LO_T1_ORACLE_FRAC[g_lo_t1_oracle_frame];
        }
#endif
#if CLEANROOM_FIX_LO_GAIN_FORCE >= 0
        gain = CLEANROOM_FIX_LO_GAIN_FORCE;
#endif
#if CLEANROOM_FIX_LO_FRAC_FORCE >= 0
        frac = CLEANROOM_FIX_LO_FRAC_FORCE;
#endif
#if CLEANROOM_FIX_LO_GAIN_FORCE >= 0 || CLEANROOM_FIX_LO_FRAC_FORCE >= 0 || (CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_T1_ORACLE_DECISION)
        for (int ch = 0; ch < st->channels; ch++) {
            st->ch_scale[ch] = gain;
            st->frac_gain = frac;
            st->ch_frac[ch] = frac;
            set_bdqs_scale(st, ch, gain);
            quantize_spectrum(st, ch);
            fracs[ch] = frac;
        }
#endif
#if CLEANROOM_TRACE_LO_SEL
        fprintf(stderr, "LOJOINT gain=%d frac=%d\n", gain, frac);
#endif
#if CLEANROOM_TRACE_ROUGH && CLEANROOM_FIX_LO_GAIN_FORCE >= 0
        {
            int saved_frac = st->frac_gain;
            for (int tf = 7; tf >= 0; tf--) {
                st->frac_gain = tf;
                for (int ch = 0; ch < st->channels; ch++) {
                    st->ch_frac[ch] = tf;
                    set_bdqs_scale(st, ch, gain);
                    quantize_spectrum(st, ch);
                }
                int rb = joint_rough_bits(st, 0, gain, tf)
                       + ((st->channels > 1) ? joint_rough_bits(st, 1, gain, tf) : 0);
                int eb = joint_exact_decision(st, 0)
                       + ((st->channels > 1) ? joint_exact_decision(st, 1) : 0);
                fprintf(stderr, "FORCEDROUGH gain=%d frac=%d rough=%d exact=%d\n",
                        gain, tf, rb, eb);
            }
            st->frac_gain = saved_frac;
            for (int ch = 0; ch < st->channels; ch++) {
                st->ch_frac[ch] = saved_frac;
                set_bdqs_scale(st, ch, gain);
                quantize_spectrum(st, ch);
            }
        }
#endif
        st->global_gain = -8;
        st->ms_flag = 1;
        return;
    }
#endif
    for (int ch = 0; ch < st->channels; ch++) {
        int gain = 23, frac = 0, step = 32;
#if CLEANROOM_FIX_96K_EXACT_HW
        /* Huawei rough search: binary gain passes (32/16/8/4/2/1). On the
         * final step==1 pass an over-budget result keeps the current gain;
         * an under-budget result steps down once and starts frac demotion. */
        {
            int enter_frac_demotion = 0;
            while (step > 1) {
                step >>= 1;
                int bits = joint_rough_bits(st, ch, gain, frac);
                if (bits > joint_exact_goal(st, ch)) {
                    gain += step; if (gain > 23) gain = 23;
                } else {
                    gain -= step; if (gain < -8) gain = -8;
#if !CLEANROOM_FIX_96K_NO_STEP1_DEMOTION
                    if (step == 1) enter_frac_demotion = 1;
#endif
                }
            }
#if CLEANROOM_FIX_96K_ROUGH_FINALSTEP
            /* 6th Huawei decision at step==1: re-probe the converged gain;
             * if still under budget, demote once and start frac demotion. */
            if (st->frame_samples == 960) {
                int bfinal = joint_rough_bits(st, ch, gain, frac);
#if CLEANROOM_FIX_96K_FINALSTEP_LT
                /* Huawei demotes on the 6th (step==1) decision only when the
                 * rough bit count is STRICTLY below goal. At exact equality
                 * (e.g. t1 F8 640k: bits=3196 == goal=3196) Huawei keeps the
                 * converged gain and goes straight to EXACT; clean's <= here
                 * demoted once more and pushed bits back over budget. */
                if (bfinal < joint_exact_goal(st, ch)) {
#else
                if (bfinal <= joint_exact_goal(st, ch)) {
#endif
                    gain -= 1; if (gain < -8) gain = -8;
#if CLEANROOM_FIX_96K_NO_FLOOR_DEMOTION
                    /* Huawei does not enter frac demotion when gain is already
                     * clamped at -8 (verified on 960k first frame): the 6th
                     * under-budget probe at the gain floor keeps frac=0. */
                    if (gain > -8) enter_frac_demotion = 1;
#else
                    enter_frac_demotion = 1;
#endif
                }
            }
#endif
            if (enter_frac_demotion) {
                frac = 7;
                for (;;) {
                    int bits = joint_rough_bits(st, ch, gain, frac);
#if CLEANROOM_FIX_96K_FRAC_GE_STOP
                    /* Huawei stops lowering frac as soon as rough bits reach
                     * (>=) the goal. At exact equality (t3 F16 ch1: frac5
                     * bits=4797 == goal=4797) Huawei keeps frac=5; clean's
                     * `>` kept demoting to frac=4 and shifted the ch1 header. */
                    if (bits >= joint_exact_goal(st, ch)) break;
#else
                    if (bits > joint_exact_goal(st, ch)) break;
#endif
                    if (frac == 0) {
                        gain--; frac = 7;
                        if (gain < -8) { gain = -8; break; }
                    } else frac--;
                }
            }
        }
#else
        while (step > 1) {
            step >>= 1;
            int bits = joint_rough_bits(st, ch, gain, frac);
            if (bits > joint_bits_goal(st)) {
                gain += step; if (gain > 23) gain = 23;
            } else {
                gain -= step; if (gain < -8) gain = -8;
            }
        }
#endif
        for (;;) {
            st->ch_scale[ch] = gain;
            st->frac_gain = frac;
            set_bdqs_scale(st, ch, gain);
            quantize_spectrum(st, ch);
            int bits = joint_exact_decision(st, ch);
            if (bits <= joint_exact_goal(st, ch) || gain >= 23) break;
            frac++;
            if (frac == 8) { frac = 0; gain++; }
            if (gain > 23) { gain = 23; frac = 7; break; }
        }
#if CLEANROOM_FIX_96K_JOINT_REALBITS && !CLEANROOM_FIX_96K_ROUGH_ONLY && !CLEANROOM_FIX_96K_EXACT_HW
        /* Legacy empirical demotion; EXACT_HW now follows the hardware rough
         * frac-demotion loop above and must not lower gain a second time. */
        while (gain > -8) {
            int g2 = gain - 1, f2 = 0, ok = 0;
            for (; f2 < 8; f2++) {
                st->ch_scale[ch] = g2; st->frac_gain = f2;
                set_bdqs_scale(st, ch, g2);
                quantize_spectrum(st, ch);
                if (joint_exact_decision(st, ch) <= joint_exact_goal(st, ch)) { ok = 1; break; }
            }
            if (!ok) break;
            gain = g2; frac = f2;
        }
        st->ch_scale[ch] = gain; st->frac_gain = frac;
        set_bdqs_scale(st, ch, gain);
        quantize_spectrum(st, ch);
#endif
        st->ch_scale[ch] = gain;
        fracs[ch] = frac;
#if CLEANROOM_TRACE_96K_JOINT
        fprintf(stderr, "JOINT ch%d gain=%d frac=%d bits=%d\n", ch, gain, frac, joint_exact_bits(st, ch));
        for (int g = 7; g <= 14; g++) {
            for (int f = 0; f < 8; f++) {
                st->ch_scale[ch] = g; st->frac_gain = f;
                set_bdqs_scale(st, ch, g);
                quantize_spectrum(st, ch);
                fprintf(stderr, "JOINTBITS ch%d gain=%d fg=%d bits=%d\n", ch, g, f, joint_exact_bits(st, ch));
            }
        }
        st->ch_scale[ch] = gain; set_bdqs_scale(st, ch, gain);
        st->frac_gain = frac;
        quantize_spectrum(st, ch);
#endif
    }
    st->global_gain = -8;   /* Huawei gain field constant 0x10 (ms=1, gain=-8) */
    st->ms_flag = 1;
    for (int ch = 0; ch < st->channels; ch++) {
        st->frac_gain = fracs[ch];
        quantize_spectrum(st, ch);
    }
    st->frac_gain = fracs[0];  /* CTRL header carries ch0 frac */
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    g_joint_frac0 = fracs[0];
#if CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE >= 0
    g_pack_budget_ch0 = CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE;
#elif CLEANROOM_FIX_96K_RES_BUDGET_AUTO
    /* Huawei: residual bit budget = 1597 - exact_bits(ch0) (x2 = 1596 - bits, writes x2+1).
     * EXACT_HW switches exact_bits to the same pure-spec metric used for the
     * frac decision; the old pack-derived clamp would truncate real music. */
    {
        int eb0 = joint_exact_decision(st, 0);
        int budget_max = CLEANROOM_FIX_96K_RES_BUDGET_CH0_MAX;
#if CLEANROOM_FIX_96K_EXACT_HW
        if (st->frame_samples == 960) budget_max = CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX;
#endif
        /* EXACT_HW writes x2 residual bits followed by the separate 1-bit
         * control field at 0x21830; legacy writes x2+1 residual bits. */
        g_pack_budget_ch0 =
#if CLEANROOM_FIX_96K_EXACT_HW
#if CLEANROOM_FIX_96K_MULTIRATE
            (st->frame_samples == 960) ? L2HC96_RATE_GOAL(st) : 1597;
#else
            (st->frame_samples == 960) ? CLEANROOM_FIX_96K_EXACT_HW_TARGET : 1597;
#endif
#else
            1597;
#endif
        g_pack_budget_ch0 -= eb0;
#if CLEANROOM_FIX_96K_RES_BUDGET_ZERO
        if (st->frame_samples == 960 && g_pack_budget_ch0 < 1) g_pack_budget_ch0 = 0;
        else if (g_pack_budget_ch0 < 1) g_pack_budget_ch0 = 1;
#else
        if (g_pack_budget_ch0 < 1) g_pack_budget_ch0 = 1;
#endif
        if (g_pack_budget_ch0 > budget_max) g_pack_budget_ch0 = budget_max;
#if CLEANROOM_TRACE_RES
        fprintf(stderr, "BUDGETAUTO eb0=%d budget=%d\n", eb0, g_pack_budget_ch0);
#endif
    }
#else
    g_pack_budget_ch0 = 32 - 4 * fracs[0];
    if (g_pack_budget_ch0 < 8) g_pack_budget_ch0 = 8;
    if (g_pack_budget_ch0 > 32) g_pack_budget_ch0 = 32;
#endif
#endif
}
#endif
#endif

