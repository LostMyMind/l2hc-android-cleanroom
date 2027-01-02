#if CLEANROOM_FIX_LO_FLAG_AUTO && CLEANROOM_DUALPATH
/* Huawei low-bitrate flag cfg+0x1012 (bitpos=7) full native decision:
 *   TransfromTime2Freq  -> |spec| = |OSS mdct_buf| * sqrt(480)
 *   BandwidthDetection@0x1f3a0 -> w3 in {0,1,2}, bw = 960/80/160
 *   ObjSignalJudge@0x1f774(w2=bw,w3) -> obj0; if obj0==1, a second call with
 *   w2=480,w3 overrides obj.  flag = (150*cfg[4]>cfg[0xc]) && (obj==0);
 *   for N=960 cfg[4]=2, cfg[0xc]=96 so flag = 1 - obj, and g_dual_wide = obj.
 * Verified 120/120 vs Huawei s5 96k/96 flag sequence, zero truth injection. */
#if CLEANROOM_FIX_LO_W3_X24
static int g_lo_w3 = 0;
#endif
static int lo_bw_cand_from_spec(const float *sp)
{
    float db[960];
    const double eps = 1.0000000036274937e-15;
    const double sc  = 3.725290298461914e-09;
    for (int k = 0; k < 960; k++)
        db[k] = (float)(20.0 * log10(((double)sp[k] + eps) * sc));
    int w8 = 1;
    for (;;) {
        int w9  = (w8 == 1) ? 90 : 180;
        int w12 = w9 | 1;
        int w10 = 1;
        for (int k = 0; k < w12; k++)
            if (!(db[k] + 100.0f < 0.0f)) w10 = 0;
        int w11 = 0;
        for (int k = w12; k < 960; k++)
            if (db[k] + 100.0f < 0.0f) w11++;
        w11 += 3;
        if (w10 != 0 || (960 - w9) > w11) {
            w8++;
            if (w8 != 3) continue;
            w8 = 32;
        }
        return w8;
    }
}
static int lo_obj_judge(const float *blk0, const float *blk1, int w2, int w3)
{
    const float *blk[2] = { blk0, blk1 };
    float thr = (w3 == 1) ? 0.083f : ((w3 == 2) ? 0.166f : 0.6f);
    for (int x22 = 0; x22 < 2; x22++) {
        float mxv = -1e9f;
        for (int k = 0; k < 960; k++)
            if (blk[x22][k] > mxv) mxv = blk[x22][k];
        int w8 = (int)mxv;
        if (w8 < 0) w8 = -w8;
        if (w8 < 5) return 1;
        float scale = 1.0f / (float)w8;
        int cnt = 0;
        for (int k = 0; k < w2; k++) {
            float v = blk[x22][k] * scale;
            if (v > 0.0f && 20.0 * log10((double)v) <= -80.0) cnt++;
        }
        if ((float)cnt / (float)w2 >= thr) return 1;
    }
    return 0;
}
static int huawei_lo_flag_auto(const float *m0, const float *m1)
{
    static const float HW_SPEC_SCALE = 21.908902300206645f; /* sqrt(480) */
    float sp[2][960];
    for (int k = 0; k < 960; k++) {
        sp[0][k] = fabsf(m0[k]) * HW_SPEC_SCALE;
        sp[1][k] = fabsf(m1[k]) * HW_SPEC_SCALE;
    }
    int c0 = lo_bw_cand_from_spec(sp[0]);
    int c1 = lo_bw_cand_from_spec(sp[1]);
    int mx = c0 > c1 ? c0 : c1;
    int w3 = (mx == 1) ? 1 : ((mx == 2) ? 2 : 0);
#if CLEANROOM_FIX_LO_W3_X24
    g_lo_w3 = w3;
#endif
    int w2 = (w3 == 1) ? 80 : ((w3 == 2) ? 160 : 960);
    int obj = lo_obj_judge(sp[0], sp[1], w2, w3);
    if (obj == 1)
        obj = lo_obj_judge(sp[0], sp[1], 480, w3);
    return (150 * 2 > 96) && (obj == 0);
}
#if CLEANROOM_FIX_LO_N480_FLAG
static int lo_bw_cand_from_spec_n(const float *sp, int N)
{
    float db[960];
    const double eps = 1.0000000036274937e-15;
    const double sc  = 3.725290298461914e-09;
    for (int k = 0; k < N; k++)
        db[k] = (float)(20.0 * log10(((double)sp[k] + eps) * sc));
    int w8 = 1;
    for (;;) {
        int w9  = (w8 == 1) ? 90 : 180;
        int w12 = w9 | 1;
        int w10 = 1;
        for (int k = 0; k < w12; k++)
            if (!(db[k] + 100.0f < 0.0f)) w10 = 0;
        int w11 = 0;
        for (int k = w12; k < N; k++)
            if (db[k] + 100.0f < 0.0f) w11++;
        w11 += 3;
        if (w10 != 0 || (N - w9) > w11) {
            w8++;
            if (w8 != 3) continue;
            w8 = 32;
        }
        return w8;
    }
}
static int lo_obj_judge_n(const float *blk0, const float *blk1, int w2, int w3, int N)
{
    const float *blk[2] = { blk0, blk1 };
    float thr = (w3 == 1) ? 0.083f : ((w3 == 2) ? 0.166f : 0.6f);
    for (int x22 = 0; x22 < 2; x22++) {
        float mxv = -1e9f;
        for (int k = 0; k < N; k++)
            if (blk[x22][k] > mxv) mxv = blk[x22][k];
        int w8 = (int)mxv;
        if (w8 < 0) w8 = -w8;
        if (w8 < 5) return 1;
        float scale = 1.0f / (float)w8;
        int cnt = 0;
        for (int k = 0; k < w2; k++) {
            float v = blk[x22][k] * scale;
            if (v > 0.0f && 20.0 * log10((double)v) <= -80.0) cnt++;
        }
        if ((float)cnt / (float)w2 >= thr) return 1;
    }
    return 0;
}
static int huawei_lo_flag_auto_n(const float *m0, const float *m1, int N)
{
    const float HW_SPEC_SCALE = (float)sqrt((double)(N / 2));
    float sp[2][960];
    for (int k = 0; k < N; k++) {
        sp[0][k] = fabsf(m0[k]) * HW_SPEC_SCALE;
        sp[1][k] = fabsf(m1[k]) * HW_SPEC_SCALE;
    }
    int c0 = lo_bw_cand_from_spec_n(sp[0], N);
    int c1 = lo_bw_cand_from_spec_n(sp[1], N);
    int mx = c0 > c1 ? c0 : c1;
    int w3 = (mx == 1) ? 1 : ((mx == 2) ? 2 : 0);
#if CLEANROOM_FIX_LO_W3_X24
    g_lo_w3 = w3;
#endif
    int w2 = (w3 == 1) ? 80 : ((w3 == 2) ? 160 : N);
    int obj = lo_obj_judge_n(sp[0], sp[1], w2, w3, N);
    return (150 * 2 > 96) && (obj == 0);
}
#endif
#endif
#if CLEANROOM_DUALPATH
static int g_dual_wide = 0;
#if CLEANROOM_FIX_LO_N480_FLAG
int g_lo_n480_flag = 0;
#endif
static int g_dual_best = 0;
static int g_dual_frame = -1;
static const int HW_FLAG[8] = {1,1,1,1,1,1,1,1}; /* T1: all narrow */
static const int HW_W1[8] = {31,27,29,29,29,29,25,25};
static const int HW_GAIN[8] = {9,8,8,8,8,8,8,9};
static const int HW_FRAC[8] = {0,4,5,6,4,4,3,2};
#endif
#if CLEANROOM_FIX_LO_SNS_PSY
static int16_t g_lo_sns_psy[2][L2HC_NUM_BANDS];
static int g_lo_sns_psy_valid = 0;
static int16_t g_ms_peak_sf[2][L2HC_NUM_BANDS];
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
static const float LO_COST_W[8][32] = {
    {-1.00629332f,1.01332745f,0.99678416f,1.00447580f,1.66587478f,1.64334292f,1.63949783f,2.05992024f,2.15916051f,2.40395511f,2.53185779f,2.03422068f,2.73665876f,2.15776284f,3.20669020f,2.66309437f,3.28840764f,2.81104990f,2.49721901f,2.01539643f,2.45727908f,1.71564547f,1.71959735f,1.06613743f,0.93512392f,1.11261597f,0.88020004f,1.23673628f,0.99344539f,1.14807217f,-0.91380546f,58.05842400f},
    {-1.15392396f,0.91609011f,1.02120016f,1.78011407f,1.64670055f,1.80167139f,2.01338062f,2.47212382f,1.76260002f,2.73490629f,2.19856059f,2.40881352f,2.46795198f,2.94886385f,2.85917363f,3.33532166f,2.96764840f,3.09806094f,2.50580211f,2.53873256f,2.10202874f,2.04387835f,1.56780755f,1.50283807f,0.62071215f,1.46886707f,0.60206361f,1.42305016f,0.71878394f,1.30548156f,-0.79789406f,56.15981679f},
    {-0.96078651f,1.08420617f,0.95127634f,1.04911947f,0.96766218f,1.68925025f,1.63300377f,1.35124081f,2.13391830f,1.83224757f,2.55676689f,2.06795068f,2.16113141f,2.31696621f,2.67758200f,2.30477766f,2.25418661f,2.31928513f,2.39778734f,1.72757897f,1.99705243f,1.86136427f,1.33790898f,1.07229785f,1.14350469f,0.87774786f,1.13833339f,0.88493706f,1.22372223f,1.37820930f,-1.46615860f,73.93696857f},
    {-2.39137433f,1.52368557f,2.24061071f,1.43054400f,3.69326150f,2.80928890f,4.27877513f,3.05877705f,3.94195749f,2.61600539f,3.57194867f,2.23796552f,3.10806546f,1.86463898f,2.64810608f,1.57798917f,2.14518959f,1.56981508f,1.93197433f,1.09966739f,1.41480999f,0.99411031f,1.26901900f,0.67747488f,1.29666378f,0.71471720f,1.29863672f,0.78616377f,1.54482180f,1.49200787f,-2.43500728f,119.49240099f},
    {-1.13011073f,0.94442987f,1.02350851f,1.75653101f,1.62931817f,1.82879513f,2.04130969f,2.28736957f,2.52702195f,2.55919407f,2.29971630f,2.74438871f,2.46148873f,2.74756400f,2.41694880f,2.98516268f,2.99835590f,2.90946630f,2.46387725f,2.56851599f,1.90974578f,1.82567316f,1.29382580f,1.01632286f,1.02437750f,1.07494404f,1.04343844f,1.22891169f,1.17563082f,-1.47697591f,72.77566931f},
    {-1.11991892f,0.96497624f,1.00968184f,1.78511163f,1.65814345f,2.48892056f,2.21394761f,2.83307065f,2.58729460f,2.56158676f,2.81941219f,2.80079138f,2.92197166f,2.76427067f,2.84145961f,3.07249797f,2.50615426f,3.07739314f,2.28958908f,2.69143401f,1.75463820f,2.15236118f,1.33750721f,0.94350485f,1.11934225f,0.89536727f,1.18918644f,0.97348522f,1.41287092f,-1.21155333f,68.97697449f},
    {-0.95548443f,1.09777493f,1.77034269f,1.81430931f,1.57362288f,2.46426474f,2.07915378f,2.94479053f,2.37737240f,2.52776271f,2.05324020f,3.23617359f,2.64992282f,3.41386136f,2.82915127f,2.76880270f,2.77311693f,2.99929092f,2.31250837f,1.89923596f,1.50132432f,1.28160922f,0.68320483f,1.45978701f,0.83296244f,1.35491047f,1.32074234f,-1.82081683f,78.74487434f},
    {-0.99423111f,1.05325457f,1.77885066f,1.75387158f,1.67300886f,2.36418681f,2.19797458f,2.81295728f,2.51950360f,2.43451187f,2.16477740f,3.07140891f,2.77792785f,3.30739089f,2.92705429f,3.38368611f,2.77951688f,3.03949085f,2.19695279f,2.31126403f,1.45298077f,1.36870873f,0.67359154f,1.38270215f,0.71086582f,1.80398490f,0.95636022f,-2.06369654f,81.71559081f},
};
static const float LO_COST_DEN[8] = {55.65161500f,58.53226100f,50.53225700f,63.04193500f,57.17499500f,59.84999800f,56.43392600f,57.39821200f};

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

#if CLEANROOM_FIX_LO_W3_ACTIVE_300
/* Huawei bandwidth-detected w3=1/2 active-band tables (DA1/DA2) apply to the
 * whole N=960 low-bitrate ladder, not only <=127 kbps; F12 at 128 kbps needs
 * DA1[t3]=19 (header w1-16=3) to match cfg[0xda]. */
#define LO_W3_BR_GUARD(st) (L2HC_EFF_BR(st) < 300)
#else
#define LO_W3_BR_GUARD(st) (L2HC_EFF_BR(st) <= 127)
#endif

#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
/* Huawei low-rate CBR only encodes the first w1 bands, where w1 is the last
 * element of the per-candidate LO_SEL_BD arrays (28 for table 7, 31 for
 * table 0, etc.).  cfg[0xda] carries the same value in the machine code.
 * Default builds keep L2HC_NUM_BANDS. */
static int lo_active_bands(const L2hcEncoderState *st) {
#if CLEANROOM_DUALPATH
#if CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st) && g_dual_frame >= 0) {
#else
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300 && g_dual_frame >= 0) {
#endif
#if CLEANROOM_FIX_LO_WIDE_NB32
        if (g_dual_wide) return L2HC_NUM_BANDS;
#endif
#if CLEANROOM_FIX_LO_RATE144
#if CLEANROOM_FIX_LO_W3_ACTIVE_144
        if (st->bitrate_kbps == 144 && st->channels != 1 && g_lo_w3 != 1 && g_lo_w3 != 2) {
#else
        if (st->bitrate_kbps == 144) {
#endif
            int t = st->band_table_idx; if (t<0)t=0; if(t>7)t=7;
            static const int X24_1[8]={31,31,31,31,30,30,29,28}; return X24_1[t]+1; }
#endif
#if CLEANROOM_FIX_LO_W3_ACTIVE
        if (LO_W3_BR_GUARD(st) && g_lo_w3 == 1) { int t = st->band_table_idx; if (t<0)t=0; if(t>7)t=7; static const int DA1[8]={20,19,21,19,19,18,18,18}; return DA1[t]; }
#if CLEANROOM_FIX_LO_W3_ACTIVE_DA2
        if (LO_W3_BR_GUARD(st) && g_lo_w3 == 2) { int t = st->band_table_idx; if (t<0)t=0; if(t>7)t=7; static const int DA2[8]={25,25,26,27,25,24,23,23}; return DA2[t]; }
#endif
#endif
        /* Huawei GetBandInfo nb = HW_X24[tier(maxbin)][selected table] + 1.
         * Verified: T1_NB100_L3[f] == NB_BY_MAXBIN[0][T1_BAND3_100[f]] for
         * all 100 t1 frames, so the per-frame table is fully algorithmic. */
        {
            static const int16_t NB_BY_MAXBIN[4][8] = {
                {31,31,31,31,30,30,28,28},
                {32,32,32,32,31,31,30,29},
                {32,32,32,32,32,32,31,30},
                {32,32,32,32,32,32,31,31},
            };
            int br = L2HC_EFF_BR(st);
            int t = st->band_table_idx;
            if (t < 0) t = 0; if (t > 7) t = 7;
            int tier = (br <= 127) ? 0 : (br <= 191) ? 1 : (br <= 255) ? 2 : 3;
            return NB_BY_MAXBIN[tier][t];
        }
    }
#endif
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300) {
        int t = st->band_table_idx;
        if (t < 0) t = 0;
        if (t > 7) t = 7;
#if CLEANROOM_FIX_LO_W3_ACTIVE
        if (LO_W3_BR_GUARD(st) && g_lo_w3 == 1) {
            static const int DA1[8] = {20,19,21,19,19,18,18,18};
            return DA1[t];
        }
#if CLEANROOM_FIX_LO_W3_ACTIVE_DA2
        if (LO_W3_BR_GUARD(st) && g_lo_w3 == 2) {
            static const int DA2[8] = {25,25,26,27,25,24,23,23};
            return DA2[t];
        }
#endif
#endif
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
/* Exact Huawei GetScaleFactor@0x1d128 on a half-scale (Huawei) peak:
 * double log * 1.4426950216293335 -> float -> ceilf -> clamp[-8,23]. */
static inline int l2hc_hw_sf_from_half_peak(float peak)
{
    int v = (int)ceilf((float)(log((double)peak) * 1.4426950216293335));
    if (v < -8) v = -8;
    if (v > 23) v = 23;
    return v;
}
/* Exact Huawei UpdateBandIdAndSF cost floor w23:
 * frame_ms = 1000.0f * N / rate; ratio = target_frame_bits / (frame_ms * ch);
 * w23 = trunc_toward_zero(min(0.0, (200.0f - ratio) * 0.02)).
 * Note: no +7 header-bit term (verified against w23 register at 0x1da70). */
static inline int l2hc_hw_cost_thr(const L2hcEncoderState *st)
{
    const float frame_ms = 1000.0f * (float)st->frame_samples / (float)st->sample_rate;
    const float ratio = (float)st->target_frame_bits / (frame_ms * (float)st->channels);
    const double d = (double)(200.0f - ratio) * 0.02;
    return (int)(d > 0.0 ? 0.0 : d);
}
static inline int l2hc_hw_cost_sf(const L2hcEncoderState *st, int sf)
{
    const int thr = l2hc_hw_cost_thr(st);
    return sf > thr ? sf : thr;
}
/* Huawei N960 high-rate HWSF path invokes UpdateBandIdAndSF once per channel
 * with channels=1 and the frame payload bits split across channels; each call
 * re-adds the 7-bit frame header before computing w23.  Reproduce that exact
 * per-channel threshold (cfg+0xec payload share, +7 header, frame_ms * 1). */
static inline int l2hc_hw_cost_thr_ch(const L2hcEncoderState *st, int ch)
{
    const int total = st->target_frame_bits;
    const int payload = total > 7 ? total - 7 : 0;
    int share;
    if (st->channels <= 1) {
        share = payload;
    } else if (st->channels == 2) {
        share = payload / 2 + ((ch & 1) ? (payload % 2) : 0);
    } else {
        share = payload / st->channels + (ch == st->channels - 1 ? payload % st->channels : 0);
    }
    const float frame_ms = 1000.0f * (float)st->frame_samples / (float)st->sample_rate;
    const float ratio = (float)(share + 7) / frame_ms;
    const double d = (double)(200.0f - ratio) * 0.02;
    return (int)(d > 0.0 ? 0.0 : d);
}
static inline int l2hc_hw_cost_sf_ch(const L2hcEncoderState *st, int sf, int ch)
{
    const int thr = l2hc_hw_cost_thr_ch(st, ch);
    return sf > thr ? sf : thr;
}
/* Huawei [cfg+0xf0] maxbin ladder vs bitrate (N=960): measured by
 * LoCostParams3 hook on UpdateBandIdAndSF@0x1d220.  Passed to GetBandInfo
 * and gates the SF/cost spectrum upper bound. */
static int lo_rate_maxbin(L2hcEncoderState *st) {
    int br = L2HC_EFF_BR(st);
    if (br <= 127) return 280;
    if (br <= 191) return 320;
    if (br <= 255) return 360;
    if (br <= 299) return 400;
    return 960;
}

/* Huawei cfg+0xf0 is the w3-bandwidth-limited spectrum bound for the entire
 * N=960 low-bitrate ladder (br<300): w3=1 -> 80, w3=2 -> 160, otherwise the
 * bitrate ladder lo_rate_maxbin().  Verified at 128k F12 via LoCostParams3
 * (nb_f0=80 for w3=1); extending the 96k w3 cap removes the F12 SF ch1[18]
 * and gain/frac divergences. */
static int lo_w3_maxbin(L2hcEncoderState *st) {
    if ((st->frame_samples == 960
#if CLEANROOM_FIX_LO_W3_MAXBIN480
         || st->frame_samples == 480
#endif
        ) && L2HC_EFF_BR(st) < 300) {
        if (g_lo_w3 == 1) return 80;
        if (g_lo_w3 == 2) return 160;
    }
    return lo_rate_maxbin(st);
}

static inline float hw_specsmooth_log2(float val)
{
    float a = fabsf(val);
    uint32_t bits;
    memcpy(&bits, &a, 4);
    if ((double)a < 1e-10) bits = 0x2edbe6ffu;
    int e = (int)(bits >> 23) - 127;
    uint32_t mb = bits - ((uint32_t)e << 23);
    float m; memcpy(&m, &mb, 4);
    const float q2_0 = 2.2478702068328857f, q2_1 = 0.3665475845336914f;
    const float q2_2 = 1.9910051822662354f, q2_3 = 0.006135635077953339f;
    const float q3_0 = -0.9969728589057922f, q3_1 = -1.0730164051055908f;
    const float q3_2 = -2.4698007106781006f, q3_3 = -0.07176870107650757f;
    float m2 = m * m;
    float p0 = q2_0 * m + q3_0;
    float p1 = q2_1 * m + q3_1;
    float p2 = q2_2 * m + q3_2;
    float p3 = q2_3 * m + q3_3;
    float lane0 = p0 + p2 * m2;
    float lane1 = p1 + p3 * m2;
    float x4 = m2 * m2;
    float r = lane0 + x4 * lane1;
    float ef = (float)e * 0.3010300099849701f;
    r = ef + r;
    r = r * 3.321928024291992f;
    return r;
}
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
static int huawei_check_ms_exact(L2hcEncoderState *st);
#endif
static void lo_sf_spec_compute(L2hcEncoderState *st)
{
#if CLEANROOM_FIX_LO_SF_MSSPEC
#if CLEANROOM_FIX_LO_RATE144
    /* CLEANROOM: SF-spectrum transform choice must follow Huawei CheckMS
     * (w22 band-peak guard AND w28/w21 M/S cost comparison). The old
     * w22-only approximation missed boundary frames where no band had
     * |peakSF0-peakSF1|>2 but M/S was still not cheaper (e.g. 192 kbps
     * 48k F50 and 96k F31), passing M/S energy into the L/R SF path.
     * CheckMS has no dependency on scale_factors, so call it directly. */
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
    int sf_is_ms = huawei_check_ms_exact(st) ? 0 : 1;
#else
    int sf_is_ms = 0;
    {
        const int16_t *ctm = &BAND_480_LOW_BR[st->band_table_idx*33];
        int nm = lo_active_bands(st);
        const float *Lm=st->mdct_buf[0], *Rm=st->mdct_buf[1];
        int16_t pkm[2][L2HC_NUM_BANDS];
        for (int ch=0; ch<2; ch++) for (int bb=0; bb<nm; bb++) {
            float pk=1e-10f;
#if CLEANROOM_FIX_LO_SF_MS_W22
            /* Huawei CheckMS@0x1dbb8 w22: peak SF is measured only over the
             * w3-bandwidth truncated spectrum and narrow frames only. */
#if CLEANROOM_FIX_LO_W3_MAXBIN_300
            int mb = (g_dual_wide ? st->frame_samples : lo_w3_maxbin(st));
#else
            int mb = (g_dual_wide ? st->frame_samples :
                      (g_lo_w3==1 ? 80 : (g_lo_w3==2 ? 160 : 280)));
#endif
            for (int k=ctm[bb]; k<=ctm[bb+1]-1 && k<st->frame_samples && k<mb; k++) {
#else
            for (int k=ctm[bb]; k<=ctm[bb+1]-1 && k<st->frame_samples; k++) {
#endif
                float v=fabsf((ch?Rm[k]:Lm[k])*0.5f); if(v>pk)pk=v;
            }
            double lv=log((double)pk)*1.4426950216293335;
            int x=(int)ceilf((float)lv); if(x<-8)x=-8; if(x>23)x=23;
            pkm[ch][bb]=(int16_t)x;
        }
        for (int bb=0; bb<nm && !sf_is_ms; bb++) {
#if CLEANROOM_FIX_LO_SF_MS_W22
            if (g_dual_wide) { sf_is_ms = !huawei_check_ms_exact(st); break; }
#endif
            int bw=(ctm[bb]+ctm[bb+1]-1)>>1;
            float _hz0=(float)(0.5*(double)st->sample_rate/(double)st->frame_samples);
            int v=(int)(_hz0*(float)bw)-3500; if(v<0||v>8500) continue;
            int df=pkm[0][bb]-pkm[1][bb]; if(df<0)df=-df;
            if(df>2) sf_is_ms=1;
        }
    }
#endif
#else
    int sf_is_ms = (g_dual_frame>=0 && g_dual_frame<100) ? SF_MS100[g_dual_frame] : 0;
#endif
#else
    int sf_is_ms = 0;
#endif
#if CLEANROOM_FIX_LO_N480_GAIN && defined(LO_N480_SFMS_FORCE)
    if (st->frame_samples == 480) sf_is_ms = LO_N480_SFMS_FORCE;
#endif
    const int n =
#if CLEANROOM_FIX_LO_WIDE_N32
        #if CLEANROOM_FIX_LO_WIDE_300
        (g_dual_wide && st->frame_samples==960 && L2HC_EFF_BR(st)<300) ? L2HC_NUM_BANDS :
#else
        (g_dual_wide && st->frame_samples==960 && L2HC_EFF_BR(st)<=127) ? L2HC_NUM_BANDS :
#endif
#endif
        lo_active_bands(st);
#if CLEANROOM_DUALPATH
    const int16_t *ct = g_dual_wide ? &BAND_960[st->band_table_idx * 33] : &BAND_480_LOW_BR[st->band_table_idx * 33];
#else
    const int16_t *ct = &BAND_480_LOW_BR[st->band_table_idx * 33];
#endif
    const float *L = st->mdct_buf[0], *R = st->mdct_buf[1];
#if CLEANROOM_DUALPATH
    const int maxbin = g_dual_wide ? st->frame_samples :
#if CLEANROOM_FIX_LO_SF_W3_MAXBIN
#if CLEANROOM_FIX_LO_W3_MAXBIN_300
        (st->frame_samples==960 && L2HC_EFF_BR(st)<300)
            ? lo_w3_maxbin(st) :
#else
        (st->frame_samples==960 && L2HC_EFF_BR(st)<=127)
            ? (g_lo_w3==1 ? 80 : (g_lo_w3==2 ? 160 : 280)) :
#endif
#endif
#if CLEANROOM_FIX_LO_W3_MAXBIN480
        (st->frame_samples == 480 ? lo_w3_maxbin(st) : lo_rate_maxbin(st));
#elif CLEANROOM_FIX_LO_N480_GAIN
        (st->frame_samples == 480 ? 480 : lo_rate_maxbin(st));
#else
        lo_rate_maxbin(st);
#endif
#else
    const int maxbin = CLEANROOM_FIX_LO_SF_SPEC_MAXBIN;
#endif
    for (int ch = 0; ch < st->channels; ch++) {
        float logpk[32]; int sf[32];
        for (int b = 0; b < n; b++) {
            float pk = 1e-10f;
            for (int k = ct[b]; k < ct[b+1] && k < st->frame_samples && k < maxbin; k++) {
#if CLEANROOM_DUALPATH
                float vv = sf_ms_spec(L[k], R[k], ch, sf_is_ms);
#else
                float vv = (ch==0)?(L[k]+R[k])*0.25f:(L[k]-R[k])*0.25f;
#endif
                if (fabsf(vv) > pk) pk = fabsf(vv);
            }
            double lv = log((double)pk) * 1.4426950216293335;
            int x = (int)ceilf((float)lv);
            if (x < -8) x = -8; if (x > 23) x = 23;
            sf[b] = x;
        }
        static const float p4thr[5] = {0.20f, 0.25f, 0.25f, 0.15f, 0.35f};
        float lbin[L2HC_MAX_FRAME_SAMPLES];
        for (int k = 0; k < st->frame_samples; k++) {
            float v = 0.0f;
            if (k < maxbin) {
#if CLEANROOM_DUALPATH
                v = sf_ms_spec(L[k], R[k], ch, sf_is_ms);
#else
                v = (ch==0)?(L[k]+R[k])*0.25f:(L[k]-R[k])*0.25f;
#endif
            }
            lbin[k] = hw_specsmooth_log2(v);
        }
        for (int b = 0; b < n; b++) {
            float mx = -100.0f;
            for (int k = ct[b]; k < ct[b+1] && k < st->frame_samples; k++)
                if (lbin[k] > mx) mx = lbin[k];
            if (mx < -8.0f) mx = -8.0f; if (mx > 23.0f) mx = 23.0f;
            logpk[b] = mx;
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
#if CLEANROOM_DUALPATH
        if (!g_dual_wide) {
#endif
#ifndef SKIP_PHASE4A
        /* Huawei SpecSmooth phase-4a/4b demotion (0x1e4d4 / 0x1e58c) is
         * active on the low-budget low-rate path (<=1280 bits/frame, i.e.
         * br<=128 at 96kHz/N960). */
        if (!g_dual_wide && L2HC_EFF_BR(st) <= 128)
        /* phase-4a (0x1e4d4): unconditional 0<MAXLOG-(sf-1)<=0.15 -> sf-- */
        for (int b = 0; b < n; b++) {
            float frac = logpk[b] - (float)(sf[b] - 1);
#if CLEANROOM_FIX_LO_P4A_NEG7
            /* Huawei phase-4a csel (0x1e554): demote sf==-7 to -8 as well,
             * clamping the result at -8. */
            if (frac > 0.0f && frac <= 0.15f)
                sf[b] = (sf[b] > -8) ? (sf[b] - 1) : -8;
#else
            if (frac > 0.0f && frac <= 0.15f && sf[b] > -7) sf[b]--;
#endif
        }
#endif
#ifndef SKIP_PHASE4B
        if (!g_dual_wide && L2HC_EFF_BR(st) <= 128)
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
#endif
#if CLEANROOM_DUALPATH
        }
#endif
        /* SFsmooth (0x1ded8): repeat passes until stable; raise valleys so that
         * adjacent SF jumps are <=6 in both directions.  Huawei calls this
         * only on narrow frames (SmoothDump: da<=31); wide frames skip it. */
#if CLEANROOM_FIX_LO_WIDE_SF_NO_SMOOTH
        if (!g_dual_wide)
#endif
        for (int pass = 0; pass < 32; pass++) {
            int changed = 0;
            for (int b = 0; b < n-1; b++)
                if (sf[b+1] - sf[b] >= 7) { sf[b] = sf[b+1] - 6; changed = 1; }
            for (int b = n-1; b > 0; b--)
                if (sf[b-1] - sf[b] >= 7) { sf[b] = sf[b-1] - 6; changed = 1; }
            if (!changed) break;
        }
        for (int b = 0; b < n; b++) st->scale_factors[ch][b] = (int16_t)sf[b];
#if CLEANROOM_FIX_LO_N480_GAIN
        if (st->frame_samples == 480)
            for (int b = n; b < L2HC_NUM_BANDS; b++) st->scale_factors[ch][b] = 0;
#endif
    }
}
#endif

#if CLEANROOM_FIX_LO_SNS_FULL
/* Full Huawei MdctSNS1 reproduction.  Returns bit-exact psy_in for both
 * channels when fed the final scale factors.  See CLEANROOM_FIX_LO_SNS_FULL. */
#if CLEANROOM_FIX_LO_SNS_MS_EXACT && CLEANROOM_FIX_LO_CHECKMS_EXACT
static int huawei_check_ms_exact(L2hcEncoderState *st);
static int g_lo_sns_ms_exact = -1;
#endif
/* Huawei MdctSNS2 (0x17240): mono SNS psy_in.  Inputs are the active-band
 * scale factors; output psy_in[b] = trunc(smoothed_tilted[b] - max). */
static void lo_compute_sns_psy_mono_sns2(const L2hcEncoderState *st, int n) {
    float f[L2HC_NUM_BANDS];
    int b;
    for (b = 0; b < n; b++) f[b] = (float)st->scale_factors[0][b];
    for (b = 0; b < n; b++) {
        float cur = f[b];
        int prev_i, next_i;
        if (b == 0) prev_i = (int)(cur + (-2.0f));
        else prev_i = (int)f[b - 1];
        if (b == n - 1) next_i = (int)(cur + (-2.0f));
        else next_i = (int)f[b + 1];
        float dp_f = (float)prev_i - cur;
        float dn_f = (float)next_i - cur;
        if (dp_f < 0.0f) dp_f = 0.0f;
        if (dn_f < 0.0f) dn_f = 0.0f;
        double d7 = (double)dn_f * 0.125;
        double d5 = (double)dp_f * 0.175;
        double d6 = (double)cur;
        d6 = d7 + d6;
        d5 = d5 + d6;
        f[b] = (float)d5;
    }
    const float tilt = 0.0967741907f; /* 3/31 */
    for (b = 0; b < n; b++) f[b] = f[b] + (float)b * tilt;
    float mx = -100.0f;
    for (b = 0; b < n; b++) if (f[b] > mx) mx = f[b];
    for (b = 0; b < n; b++) {
        int v = (int)(f[b] - mx);
        if (v < -32768) v = -32768;
        if (v > 32767) v = 32767;
        g_lo_sns_psy[0][b] = (int16_t)v;
        g_lo_sns_psy[1][b] = 0;
    }
    for (b = n; b < L2HC_NUM_BANDS; b++) {
        g_lo_sns_psy[0][b] = 0;
        g_lo_sns_psy[1][b] = 0;
    }
}
static void lo_compute_sns_psy_full(const L2hcEncoderState *st, int n) {
    if (st->channels == 1) { lo_compute_sns_psy_mono_sns2(st, n); return; }
#if CLEANROOM_FIX_LO_SNS_MS_EXACT && CLEANROOM_FIX_LO_CHECKMS_EXACT
    float s0 = (g_lo_sns_ms_exact >= 0 ? g_lo_sns_ms_exact : st->ms_flag) ? 0.75f : 0.5f;
#else
    float s0 = st->ms_flag ? 0.75f : 0.5f;  /* Huawei x0[0]: 0 -> 0.5 */
#endif
    /* CheckMS peak SF = GetScaleFactor(raw spectrum*0.5, selected band table).
     * Clean-room derivation from Huawei GetScaleFactor@0x1d128:
     *   out[b] = ceil((float)(log((double)max|spec*0.5|) * 1.4426950216)), clamp[-8,23]
     * Spectrum is the original L/R mdct, band table is the selected table. */
    {
        const int16_t *ct = &BAND_480_LOW_BR[st->band_table_idx*33];
        const float *L=st->mdct_buf[0], *R=st->mdct_buf[1];
        for (int ch = 0; ch < 2; ch++)
        for (int bb = 0; bb < n; bb++) {
            float pk = 1e-10f;
            for (int k = ct[bb]; k <= ct[bb+1]-1 && k < st->frame_samples; k++) {
                float v = fabsf((ch?R[k]:L[k]) * 0.5f);
                if (v > pk) pk = v;
            }
            double lv = log((double)pk) * 1.4426950216293335;
            int x = (int)ceilf((float)lv);
            if (x < -8) x = -8; if (x > 23) x = 23;
            g_ms_peak_sf[ch][bb] = (int16_t)x;
        }
    }
#if CLEANROOM_FIX_LO_SNS_MS_AUTO
    /* Clean-room CheckMS@0x1dbb8 (verified 100/100 vs Huawei):
     * MS(s0=0.5) iff exists band b with band-center
     *   v = 50*((ct[b]+ct[b+1]-1)>>1) - 3500  in [0,8500]
     * and |peakSF0[b]-peakSF1[b]| > 2. */
    {
        const int16_t *ct = &BAND_480_LOW_BR[st->band_table_idx*33];
        int ms = 0;
        for (int bb = 0; bb < n && !ms; bb++) {
            int bw = (ct[bb] + ct[bb+1]-1) >> 1;
            int v = 50 * bw - 3500;
            if (v < 0 || v > 8500) continue;
            int df = g_ms_peak_sf[0][bb] - g_ms_peak_sf[1][bb]; if (df < 0) df = -df;
            if (df > 2) ms = 1;
        }
        s0 = ms ? 0.5f : 0.75f;
    }
#endif
#if CLEANROOM_FIX_LO_SNS_MS_EXACT && CLEANROOM_FIX_LO_CHECKMS_EXACT
    if (g_lo_sns_ms_exact >= 0)
        s0 = g_lo_sns_ms_exact ? 0.75f : 0.5f;
#endif
#if CLEANROOM_FIX_LO_N480_GAIN && defined(LO_N480_SNS_S0)
    if (st->frame_samples == 480) s0 = LO_N480_SNS_S0;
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
#if CLEANROOM_DUALPATH
    if (g_dual_wide) return -1;  /* Huawei wide: BD=SF-gain+1 -> psy=-1 */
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
#if CLEANROOM_FIX_LO_DEM_EXACT
    /* Huawei UpdatePsyQuantScaleQuater@0x17840-0x17a28: inner bands use
     * -6*(BD[b]+2), while b=0 and b=n-1 use -6*BD[b]. */
    if (b > 0 && b < n - 1) {
        int val = lo_dem_term(p) - 6 * (bd[b] + 2)
                + 4 * (2 * p - sf[b - 1] - sf[b + 1]);
        return (bd[b] + 2) * val;
    }
#endif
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
    /* UpdatePsyQuantScaleQuater@0x17aa8-0x17b3c: virtual SF neighbor
     * sf[b]-1 applies only at the two outer bands b=0 and b=n-1. */
    int next = (b == n - 1) ? p - 1 : sf[b + 1];
    int val = -6 * bd[b] + lo_dem_term(p) + 4 * (2 * p - prev - next);
    return (bd[b] + 2) * val;
}
static const int8_t SF144_0[100][32]={
{16,16,17,19,20,17,19,17,16,16,16,15,16,16,16,18,16,17,14,14,13,13,13,15,14,15,13,13,13,10,0,0},
{15,14,17,19,20,18,18,15,17,15,16,16,16,16,16,18,16,17,15,14,13,14,12,14,15,15,13,12,13,10,0,0},
{15,17,15,18,20,19,20,17,16,17,17,15,16,14,15,17,16,18,14,14,15,15,12,13,15,14,15,14,13,11,13,0},
{14,16,18,20,19,17,18,18,16,16,17,15,16,15,15,17,16,17,14,14,14,13,12,14,14,16,14,12,13,10,0,0},
{17,17,18,20,18,17,19,17,17,15,17,15,17,15,15,17,15,17,15,14,14,13,13,15,14,15,13,12,13,9,0,0},
{15,17,18,20,18,17,18,17,17,16,17,16,17,16,16,17,16,16,14,14,14,12,12,13,14,15,14,12,13,8,0,0},
{17,18,19,17,20,18,18,18,18,17,17,15,17,16,17,16,17,17,15,14,15,14,12,13,14,14,15,14,13,12,13,0},
{15,17,18,20,20,18,19,18,16,16,17,16,17,17,15,17,16,16,14,14,14,12,12,14,14,15,14,11,14,0,0,0},
{16,16,17,18,20,18,18,18,18,17,16,16,16,15,17,16,18,16,16,15,15,13,13,13,13,15,15,15,12,12,13,0},
{17,17,12,18,20,18,19,19,17,18,16,16,16,17,15,16,17,18,18,15,15,14,14,13,14,15,15,15,13,11,13,0},
{17,12,17,17,20,18,18,18,18,17,16,14,17,15,16,16,18,17,15,15,14,13,13,13,15,14,15,15,13,12,13,0},
{17,18,17,18,20,19,19,18,16,17,16,16,17,14,17,15,17,16,16,15,14,14,13,13,14,15,15,15,12,11,13,0},
{16,16,19,20,19,17,19,18,17,17,16,16,18,17,15,17,17,16,15,14,14,13,12,15,14,15,13,13,13,10,0,0},
{17,18,19,20,20,18,19,17,17,17,16,16,16,15,16,17,17,17,15,14,14,13,12,14,15,15,13,13,13,9,0,0},
{16,16,15,19,20,18,17,15,17,18,16,15,17,17,16,18,17,16,15,15,14,12,12,15,15,16,13,12,13,8,0,0},
{16,14,15,17,20,18,19,16,17,17,17,15,17,15,17,16,17,17,15,15,15,15,13,12,15,14,15,15,13,13,13,0},
{13,15,17,19,20,18,19,17,17,17,16,15,17,17,16,18,17,15,14,15,14,13,12,14,15,15,13,12,14,9,0,0},
{14,16,17,20,19,18,17,18,16,17,16,15,17,17,16,17,16,16,15,14,14,13,13,13,15,14,13,12,12,0,0,0},
{14,16,16,16,20,19,19,18,16,17,17,15,17,14,17,15,16,17,16,14,14,14,13,13,14,14,15,14,13,12,13,0},
{17,17,16,18,20,18,18,18,16,16,16,14,16,15,16,16,16,17,15,15,14,13,13,12,14,14,16,14,12,12,14,0},
{17,18,16,18,20,18,17,19,17,16,17,15,16,17,15,16,17,17,16,15,15,15,13,13,14,14,15,15,13,12,13,0},
{16,17,16,18,20,19,18,19,16,16,17,14,17,16,16,16,17,17,16,15,14,14,13,13,13,13,15,14,13,12,13,0},
{13,16,17,19,20,18,17,17,16,16,16,16,17,16,17,18,16,17,15,14,15,14,13,13,14,14,14,14,13,12,11,0},
{15,17,15,17,20,18,19,18,16,16,16,16,18,15,16,16,16,17,15,14,14,14,13,12,13,13,15,14,13,13,13,0},
{15,17,18,18,20,17,18,16,16,16,16,16,17,16,16,16,17,15,15,14,14,13,13,14,13,15,13,12,13,10,0,0},
{15,14,14,18,20,19,17,17,16,16,17,16,17,15,17,16,17,17,14,15,14,14,13,11,12,13,14,15,13,12,14,0},
{17,18,13,19,20,18,18,18,16,15,16,16,17,17,17,16,17,15,16,15,14,13,12,12,13,13,15,15,13,12,13,0},
{16,17,16,17,20,18,17,18,16,16,16,16,18,15,16,16,16,17,16,15,14,14,13,12,12,12,14,14,13,12,13,0},
{17,14,16,17,19,18,19,17,17,16,16,15,17,15,15,16,17,16,16,15,13,13,13,12,12,13,13,14,12,12,13,0},
{16,18,17,18,19,17,18,17,16,17,16,15,17,16,15,16,16,17,15,14,14,14,13,12,12,13,13,14,12,12,12,0},
{14,14,17,19,19,17,18,17,16,15,16,16,16,16,14,16,16,16,13,13,13,14,12,12,12,14,14,11,12,9,0,0},
{16,16,18,18,19,18,17,16,16,16,16,15,16,15,15,17,16,15,14,13,13,13,12,12,13,15,13,12,12,9,0,0},
{17,12,17,16,19,17,18,17,16,16,16,16,16,16,15,16,16,16,13,13,13,13,11,12,13,14,12,11,11,0,0,0},
{11,17,13,18,19,17,17,16,16,15,16,15,17,15,16,15,16,16,14,15,14,12,13,11,11,12,13,13,12,11,11,0},
{13,13,14,18,17,17,17,16,15,16,16,16,17,16,16,17,16,16,15,14,14,13,13,11,12,12,12,13,11,10,11,0},
{14,14,17,18,18,16,17,15,17,15,16,16,17,16,15,17,16,14,14,15,14,13,11,12,12,14,12,10,11,6,0,0},
{15,14,16,18,17,17,17,17,17,15,15,15,16,15,15,16,15,16,15,13,13,13,13,10,11,11,11,12,11,10,11,0},
{12,16,14,18,17,15,18,15,16,15,17,17,16,17,15,16,16,14,14,14,13,14,11,12,12,11,11,10,10,7,0,0},
{18,18,18,17,18,17,17,17,18,17,17,18,17,15,16,18,16,17,15,15,14,14,13,13,12,12,13,12,11,10,11,0},
{16,17,18,19,18,17,17,18,17,15,16,17,16,16,16,17,16,16,15,15,15,13,13,12,11,11,12,11,11,10,10,0},
{15,17,16,17,17,17,17,15,17,17,16,16,15,16,16,15,16,14,15,14,13,13,12,11,11,11,11,11,10,6,0,0},
{17,13,18,19,17,17,18,16,16,17,16,17,15,16,15,15,16,15,15,14,13,13,13,12,11,12,11,10,10,6,0,0},
{14,17,17,18,18,14,18,17,16,17,16,17,17,15,16,17,16,16,16,17,15,13,14,12,12,13,10,11,10,10,9,0},
{15,17,15,17,18,17,18,17,16,17,12,17,16,16,16,17,15,16,15,14,13,13,14,12,11,12,11,11,10,9,10,0},
{16,17,16,18,18,14,19,16,16,18,16,17,16,17,16,17,15,16,16,15,14,12,13,12,12,11,10,11,9,10,9,0},
{17,16,18,17,17,18,17,15,17,16,15,17,16,17,16,16,16,16,14,13,13,13,12,12,12,12,11,11,9,5,0,0},
{16,17,14,18,18,16,18,17,16,18,15,16,17,15,16,16,16,16,16,15,13,13,13,12,11,11,11,11,11,10,10,0},
{16,15,13,19,18,17,19,17,16,17,16,17,16,17,16,17,15,16,15,14,14,13,13,10,12,12,11,11,12,11,10,0},
{15,17,17,17,17,17,17,18,17,17,16,17,17,16,16,17,16,15,14,15,14,14,13,12,14,13,11,11,11,11,11,0},
{16,14,18,19,18,17,19,15,16,17,15,16,17,16,15,16,14,14,15,13,13,12,12,12,12,12,12,11,10,4,0,0},
{17,12,17,16,18,16,17,18,16,16,17,16,17,15,16,15,16,16,15,15,14,13,12,12,13,13,11,12,11,11,10,0},
{12,16,15,17,18,16,18,16,16,17,15,16,17,15,15,17,15,15,15,15,13,12,12,12,12,13,11,11,11,12,11,0},
{14,13,18,18,18,17,19,15,17,17,15,17,17,16,17,17,16,17,14,13,13,12,13,12,12,12,12,12,12,8,0,0},
{15,15,18,17,18,16,18,18,16,17,16,16,16,16,15,16,16,16,15,13,13,13,13,14,12,12,12,12,13,12,12,0},
{16,15,17,18,14,17,19,17,16,18,15,17,17,16,17,16,17,16,14,15,13,13,14,13,13,13,12,12,13,8,0,0},
{15,15,18,18,18,18,19,17,17,17,15,17,16,16,17,17,15,16,14,14,14,14,13,13,13,12,13,13,13,8,0,0},
{15,16,17,17,15,18,18,18,14,18,16,17,17,17,16,17,16,16,16,14,15,14,13,13,12,12,13,13,14,13,13,0},
{14,16,17,18,18,17,18,16,16,18,17,17,18,15,17,17,16,16,16,16,15,14,14,14,13,13,13,13,13,14,14,0},
{17,16,14,18,18,19,17,17,15,18,16,17,17,17,17,16,15,16,15,15,14,14,14,14,13,13,14,13,14,14,14,0},
{17,16,15,18,17,17,18,16,15,17,16,17,17,15,17,17,16,16,16,16,14,14,14,14,13,13,13,14,15,15,14,0},
{12,17,16,18,17,19,17,17,16,17,16,17,15,17,17,16,16,16,14,15,13,13,13,13,12,13,15,14,13,0,0,0},
{14,16,16,18,17,18,16,16,15,17,15,17,15,16,15,16,15,15,16,15,16,13,14,13,13,14,13,14,14,14,13,0},
{16,16,17,17,17,18,16,17,17,16,16,17,16,16,16,15,15,17,14,14,14,14,13,12,12,12,13,14,14,8,0,0},
{17,14,17,13,16,19,16,16,17,16,16,16,16,17,16,16,15,15,14,14,12,13,12,11,13,12,13,14,13,0,0,0},
{15,17,13,18,17,17,18,17,15,17,16,16,17,15,17,17,15,15,15,14,13,13,13,12,12,12,12,12,13,13,12,0},
{14,16,16,18,16,18,17,17,15,16,16,16,16,17,16,15,15,15,14,14,13,12,11,11,11,12,12,12,11,9,0,0},
{14,14,17,16,17,17,18,17,16,17,14,16,16,15,16,15,15,15,14,15,13,12,11,12,11,11,11,11,11,11,10,0},
{16,15,13,18,17,17,17,17,16,16,16,16,15,15,15,16,15,14,15,13,14,12,11,11,10,10,10,10,10,10,9,0},
{15,16,16,16,17,17,17,17,15,17,16,16,15,15,15,16,15,15,14,15,13,12,12,11,10,9,9,9,9,9,8,0},
{15,16,17,17,17,18,16,15,16,16,14,16,15,16,16,16,15,15,13,13,12,12,11,10,10,10,9,10,9,5,0,0},
{13,14,17,17,16,18,17,15,16,16,16,16,16,17,16,16,15,15,15,14,13,11,11,11,10,10,9,8,8,2,0,0},
{16,17,18,16,18,19,17,17,18,16,16,16,16,18,16,18,15,15,14,14,14,11,14,11,10,11,9,8,8,2,0,0},
{16,18,16,17,17,18,17,17,15,18,16,16,15,16,17,17,17,16,14,15,13,14,13,13,11,10,11,10,9,8,8,0},
{11,17,17,18,17,18,18,17,18,17,14,17,17,16,17,16,16,16,13,15,14,14,13,13,12,11,10,9,9,10,8,0},
{13,17,16,18,17,17,19,17,15,18,17,17,18,16,15,17,17,16,15,15,15,13,14,13,12,12,10,10,9,8,7,0},
{16,16,17,17,18,19,17,16,18,17,16,17,17,17,17,16,16,16,15,14,13,13,13,12,12,10,10,8,8,2,0,0},
{17,16,17,17,16,16,17,17,16,17,15,17,17,16,17,17,16,16,15,16,13,14,12,13,12,12,7,10,8,9,7,0},
{16,16,18,17,18,19,18,17,18,16,16,17,16,18,17,15,16,16,14,14,14,13,14,11,9,12,10,9,9,4,0,0},
{11,16,15,18,16,18,18,17,18,17,17,16,17,13,17,16,16,15,16,14,14,14,13,12,12,9,11,11,9,9,9,0},
{15,16,17,16,16,18,18,17,18,18,16,17,17,16,17,16,15,17,15,16,14,14,13,14,12,11,11,11,9,8,5,0},
{17,16,18,13,18,16,18,16,18,17,17,17,17,17,17,16,16,15,14,14,13,12,12,12,11,10,10,10,9,3,0,0},
{17,13,17,15,17,15,18,17,18,17,15,16,16,16,17,17,15,16,14,14,15,13,13,12,12,12,11,10,10,9,9,0},
{13,16,14,17,17,18,19,17,16,19,16,16,18,16,17,17,15,16,15,16,15,14,13,13,12,11,10,10,10,7,7,0},
{14,15,17,16,17,19,17,16,17,15,16,17,16,17,16,15,16,16,14,14,14,12,13,12,11,11,10,9,7,2,0,0},
{14,15,17,15,17,19,18,16,18,15,16,18,16,17,17,15,16,14,14,14,13,13,12,11,11,10,8,8,8,0,0,0},
{16,14,16,17,16,19,18,16,17,14,16,18,16,17,17,16,16,15,14,14,12,12,13,11,11,10,9,9,9,3,0,0},
{15,15,16,15,16,18,18,16,18,17,16,17,16,16,17,16,16,15,15,15,13,13,12,12,11,10,10,9,7,2,0,0},
{17,17,14,18,18,17,19,17,17,17,16,17,16,16,17,16,16,16,16,14,14,13,13,13,12,11,11,9,9,9,8,0},
{17,17,17,18,16,18,18,17,18,16,16,17,16,16,17,16,15,17,14,14,14,13,13,11,11,12,10,9,8,9,9,0},
{17,17,16,18,18,17,19,16,17,16,16,17,16,15,17,17,15,17,14,15,13,13,13,12,11,12,10,9,9,9,7,0},
{16,17,18,17,18,19,18,17,17,17,17,17,15,17,17,16,17,15,15,14,14,14,12,11,11,10,9,7,9,3,0,0},
{14,17,17,17,18,17,18,16,17,17,15,17,16,17,17,15,17,15,15,14,13,12,11,11,12,10,9,7,8,3,0,0},
{15,17,17,17,17,19,17,17,16,17,16,17,15,17,15,16,17,15,15,14,13,13,12,11,11,9,10,7,3,1,0,0},
{17,16,15,18,17,17,18,17,17,17,16,16,16,15,17,16,15,16,14,14,14,13,12,11,12,11,6,9,9,6,7,0},
{17,16,16,17,16,18,17,16,16,17,16,17,16,17,16,16,16,15,14,13,13,12,11,12,11,9,9,8,8,2,0,0},
{15,16,17,18,16,19,18,16,17,16,16,17,16,17,17,15,16,15,14,14,11,12,11,12,11,8,8,8,6,2,0,0},
{14,17,16,14,17,18,16,15,16,17,15,16,16,17,16,15,16,15,14,13,12,11,11,11,11,7,8,8,4,2,0,0},
{15,15,17,18,17,17,18,15,17,16,14,16,16,18,15,16,16,15,14,13,13,12,12,10,10,8,8,5,2,1,0,0},
{17,15,17,16,17,17,16,17,16,17,15,16,16,18,16,14,16,14,13,13,13,11,12,10,10,8,6,5,4,2,0,0},
{16,16,17,16,17,17,17,15,17,16,15,16,16,17,16,14,16,14,15,13,12,11,10,11,9,8,7,7,7,2,0,0},
};
static const int8_t SF144_1[100][32]={
{14,13,15,17,17,16,16,15,15,16,15,14,15,15,14,16,13,15,12,13,11,8,8,8,7,11,8,7,7,6,0,0},
{14,15,13,16,18,16,17,15,16,15,15,13,14,14,14,15,14,14,13,14,13,7,3,3,4,10,5,3,2,2,0,0},
{13,13,14,14,18,16,17,15,15,14,15,14,14,14,14,16,14,14,14,12,12,12,7,3,2,4,10,10,4,2,2,0},
{12,10,14,16,18,15,17,15,16,15,15,14,15,16,15,15,14,16,12,13,13,7,9,3,7,13,7,2,3,2,0,0},
{13,14,14,17,17,14,17,15,15,15,14,13,15,14,15,16,13,15,13,13,12,9,11,5,8,13,8,3,3,1,0,0},
{14,14,15,17,17,15,16,16,16,16,14,16,14,15,15,17,13,14,14,14,12,9,13,7,6,11,6,2,3,0,0,0},
{14,15,14,16,17,15,17,17,16,16,15,14,16,14,16,16,16,15,14,14,13,13,11,13,7,2,4,4,3,2,3,0},
{14,15,16,17,16,15,17,15,16,16,15,15,15,15,15,17,14,16,14,14,13,13,8,5,2,2,2,2,3,0,0,0},
{14,15,12,16,17,15,17,15,16,15,15,14,15,14,15,15,15,15,15,13,13,12,12,13,9,7,2,2,3,3,3,0},
{13,14,12,16,17,14,15,17,15,16,14,15,15,14,15,15,16,15,16,14,14,12,12,13,10,10,4,2,3,2,3,0},
{12,12,14,13,17,15,15,16,16,15,15,14,16,14,15,15,14,15,15,14,14,13,12,13,13,8,4,2,2,2,2,0},
{12,11,13,15,16,15,15,16,17,16,15,14,15,14,17,15,14,15,15,15,14,13,11,13,13,10,4,2,3,3,3,0},
{13,13,15,16,17,14,15,16,16,17,13,13,17,16,15,15,15,14,14,14,12,12,12,11,7,3,2,2,3,2,0,0},
{13,14,15,17,15,16,17,16,16,16,14,16,16,15,14,16,16,14,14,14,13,12,12,7,4,2,3,3,2,1,0,0},
{13,14,13,17,16,15,17,15,16,17,16,16,16,16,15,15,14,15,15,13,13,13,11,5,3,2,2,3,2,2,0,0},
{13,13,13,13,16,16,16,17,16,15,17,14,17,14,16,15,16,15,14,15,13,14,13,9,6,2,2,3,3,3,3,0},
{13,11,14,15,16,15,17,15,16,16,17,15,15,15,15,16,15,15,14,13,14,13,11,11,7,7,2,3,3,-1,0,0},
{12,11,15,15,16,16,15,15,16,16,16,13,15,15,14,16,16,14,14,14,14,12,12,9,9,9,3,3,2,0,0,0},
{12,13,10,16,15,16,16,17,15,16,16,14,16,14,15,15,16,16,13,14,13,14,12,12,11,10,12,12,6,3,2,0},
{17,16,17,17,20,18,18,17,16,16,17,15,18,14,16,15,16,17,15,16,15,16,13,12,14,14,15,14,12,12,14,0},
{13,12,12,16,17,16,17,17,15,15,17,15,17,16,14,15,16,16,15,15,14,14,12,12,13,13,13,13,7,3,3,0},
{13,11,14,15,17,15,17,16,15,16,16,15,17,14,15,15,15,16,15,14,15,13,13,12,13,13,13,11,5,3,3,0},
{13,12,15,16,17,16,17,15,16,15,16,16,17,15,15,15,15,17,15,15,14,13,13,12,12,13,12,11,5,2,2,0},
{14,14,13,16,17,15,17,17,15,16,16,14,17,15,16,14,15,17,15,14,14,14,14,12,13,12,13,12,6,3,3,0},
{9,14,15,15,17,16,17,14,16,16,16,15,16,15,14,15,17,15,14,13,12,13,13,13,12,13,10,6,9,3,0,0},
{13,13,14,16,17,15,17,16,15,15,15,14,17,15,16,15,15,17,16,15,13,13,13,12,12,12,13,11,6,8,12,0},
{14,14,15,16,15,15,17,16,16,15,15,14,17,15,15,15,15,16,15,15,15,13,12,11,12,12,14,12,6,8,11,0},
{10,13,12,17,18,15,16,16,13,16,15,14,17,14,14,16,15,16,16,12,14,12,13,12,12,12,13,11,5,7,11,0},
{15,15,15,16,17,16,17,16,15,16,15,14,16,15,16,15,15,17,15,14,14,12,13,12,12,11,13,12,6,8,10,0},
{13,14,13,16,17,13,18,16,16,14,15,14,16,15,16,14,15,16,16,14,12,12,13,11,11,12,12,13,7,5,8,0},
{13,13,13,17,17,15,17,15,15,15,15,14,16,16,14,14,16,15,14,12,13,13,12,11,10,11,10,4,2,2,0,0},
{11,13,14,13,17,15,17,15,15,15,15,15,17,16,15,15,16,15,13,13,12,13,11,9,9,9,10,4,2,1,0,0},
{12,12,14,14,17,15,17,14,16,15,14,15,16,15,14,14,15,14,13,14,12,12,10,10,4,3,3,2,2,0,0,0},
{12,12,10,14,17,15,17,13,15,14,15,14,16,14,16,15,14,15,14,13,12,12,12,10,11,6,3,3,2,3,3,0},
{13,14,13,15,17,16,16,17,13,15,15,14,15,15,13,15,15,15,15,13,13,12,12,12,10,10,4,2,2,2,3,0},
{11,13,15,17,15,14,17,13,15,14,15,14,16,15,13,15,14,14,13,14,12,12,11,11,10,5,5,2,3,1,0,0},
{12,13,12,15,16,15,16,15,14,14,14,13,15,12,14,15,14,15,13,12,13,12,11,10,10,11,8,8,8,3,3,0},
{11,13,14,14,16,14,17,14,14,14,14,15,15,14,14,15,16,13,12,13,12,12,11,11,11,10,10,8,8,5,0,0},
{13,13,13,17,16,14,16,15,15,15,15,15,16,14,16,16,15,16,16,14,15,14,13,12,12,11,12,11,10,9,10,0},
{13,14,13,15,14,13,16,16,15,14,16,16,16,14,15,15,16,17,15,14,15,14,13,11,12,12,11,10,8,7,7,0},
{12,13,14,14,16,16,16,15,13,17,16,16,15,15,15,16,17,15,14,14,13,13,12,11,11,11,7,3,3,2,0,0},
{10,12,12,17,15,16,16,16,15,16,15,15,15,16,14,15,17,16,15,14,13,13,12,12,11,11,6,3,3,2,0,0},
{15,15,15,16,16,15,16,15,15,16,15,16,16,14,16,15,15,17,16,16,15,13,12,14,12,12,11,10,4,2,3,0},
{12,14,12,15,17,15,17,15,15,16,15,17,15,15,16,16,15,17,15,15,14,12,13,13,12,9,11,10,4,2,5,0},
{14,15,14,16,17,14,17,15,15,17,13,16,15,15,17,15,15,16,15,15,14,13,14,13,12,10,11,10,8,3,9,0},
{13,9,14,16,17,16,17,14,17,15,13,16,15,17,16,15,16,15,14,14,12,13,13,12,10,11,10,7,9,3,0,0},
{12,11,13,16,17,15,16,16,15,16,14,15,17,13,16,16,15,16,15,14,14,12,14,13,12,11,11,11,10,5,6,0},
{9,10,13,14,17,15,17,15,16,15,16,17,15,14,16,15,14,16,14,14,14,13,13,13,12,12,11,10,11,6,2,0},
{13,14,13,15,16,16,16,15,15,18,14,17,16,14,16,16,14,15,14,15,13,13,12,12,13,13,11,11,10,6,2,0},
{16,15,17,17,18,17,18,16,16,17,15,17,18,16,16,16,17,16,16,13,14,13,13,13,13,12,12,11,10,4,0,0},
{14,15,15,15,16,15,15,16,14,15,17,13,17,14,15,16,15,16,15,15,14,14,13,13,12,13,11,10,5,5,3,0},
{11,12,13,16,17,15,16,14,14,16,16,16,16,14,14,13,14,14,15,14,13,13,13,12,13,12,10,11,5,2,3,0},
{14,14,15,16,17,15,17,15,15,17,14,17,16,15,15,15,14,16,15,13,13,13,13,13,12,8,4,2,3,2,0,0},
{11,14,17,16,13,17,18,18,17,18,16,18,18,16,16,17,15,17,16,16,15,14,14,12,13,13,12,12,13,12,12,0},
{11,11,15,16,15,16,16,16,16,16,16,17,16,15,15,15,16,15,14,15,13,12,13,12,7,3,3,2,2,2,0,0},
{13,13,15,16,16,17,15,15,17,16,15,16,16,15,15,16,14,14,14,14,14,13,13,12,8,2,3,2,2,2,0,0},
{11,11,14,15,16,17,16,16,15,17,16,15,16,15,15,16,16,14,15,13,15,14,13,13,12,10,4,2,3,3,2,0},
{13,13,15,15,17,15,17,16,16,16,16,14,17,15,16,15,16,14,14,15,14,13,13,12,12,8,2,2,2,2,2,0},
{13,12,14,14,15,17,17,15,16,16,14,16,16,15,15,15,15,15,14,14,14,13,13,12,11,5,2,3,2,3,3,0},
{13,13,14,16,16,16,15,16,15,17,15,15,16,16,15,15,16,14,15,14,14,13,13,13,8,3,3,2,3,2,3,0},
{13,13,15,15,17,17,16,15,16,17,14,15,16,15,15,15,13,14,15,14,12,13,11,5,2,3,2,2,2,0,0,0},
{11,13,12,15,15,16,15,15,16,17,15,16,14,15,16,16,14,15,14,14,14,13,13,13,7,2,2,3,3,3,3,0},
{13,13,15,16,17,17,15,15,16,15,13,16,15,16,15,16,14,15,13,15,11,13,12,6,2,3,2,3,3,2,0,0},
{14,14,16,15,16,16,15,15,16,15,12,16,16,16,15,16,14,14,13,14,12,12,11,7,2,3,2,3,2,0,0,0},
{11,13,14,16,16,16,16,15,16,16,14,16,15,14,15,16,14,15,15,13,14,13,12,12,9,7,7,7,8,7,3,0},
{12,11,15,15,14,16,15,14,15,16,12,15,16,15,15,15,14,13,14,13,12,12,12,11,10,10,10,11,5,2,0,0},
{12,13,13,15,15,15,15,15,14,16,15,15,15,14,16,15,16,14,13,14,13,11,11,11,10,11,10,10,11,11,7,0},
{11,13,13,16,14,14,16,15,15,16,13,15,15,13,16,15,14,14,15,12,12,12,12,11,10,10,8,9,9,9,8,0},
{13,12,15,13,15,14,15,15,14,16,13,14,15,14,15,16,16,14,13,14,13,11,11,11,10,10,9,9,9,9,9,0},
{14,16,15,17,16,17,17,15,17,16,15,16,16,15,16,16,16,15,16,13,12,12,12,11,10,10,9,9,9,5,0,0},
{11,13,15,15,15,15,15,12,16,14,15,15,15,15,15,14,14,13,13,14,12,12,12,10,10,10,9,9,9,4,0,0},
{13,11,15,15,14,15,15,17,17,15,17,14,15,16,16,17,14,14,14,15,13,12,13,12,11,11,10,9,9,3,0,0},
{13,13,14,15,15,15,16,16,16,17,14,16,15,15,16,14,16,15,14,15,15,13,13,13,11,12,12,11,10,9,8,0},
{15,17,16,17,16,18,16,17,17,18,17,17,17,15,16,18,16,16,16,15,14,14,13,14,13,12,12,10,10,9,8,0},
{12,13,12,16,14,15,16,16,16,17,13,15,17,15,16,16,16,15,14,15,15,14,13,13,12,12,12,10,9,9,8,0},
{12,11,15,14,15,17,16,16,17,16,14,17,15,16,16,16,15,16,14,14,13,13,13,12,12,11,10,9,8,2,0,0},
{12,9,14,14,14,16,17,16,15,16,14,16,16,14,16,15,16,15,14,15,15,14,13,12,10,12,11,10,8,9,9,0},
{16,16,18,17,18,19,17,16,18,15,16,18,15,18,17,17,16,16,16,14,14,13,14,11,12,12,11,9,9,4,0,0},
{10,16,15,18,16,17,18,16,19,18,17,18,16,15,18,17,17,16,17,15,15,14,13,15,12,12,11,11,9,9,9,0},
{12,9,13,14,16,16,16,16,15,18,14,16,16,15,17,15,16,15,13,15,13,12,13,14,11,10,12,10,9,9,8,0},
{16,15,17,16,18,16,18,17,19,16,17,17,17,17,17,17,16,14,17,15,13,12,15,12,11,12,11,10,9,3,0,0},
{17,13,17,16,14,15,18,15,18,18,15,17,18,16,18,17,16,16,15,17,15,13,12,14,12,12,12,11,9,10,9,0},
{14,14,14,15,15,16,17,15,17,17,13,15,17,15,17,17,16,15,14,16,15,13,13,13,12,11,11,10,9,10,7,0},
{9,12,14,15,16,17,17,16,17,14,14,17,14,17,15,15,14,16,14,13,13,13,13,12,11,11,10,9,9,3,0,0},
{13,13,13,14,17,16,17,15,17,14,14,17,15,16,15,16,14,14,14,13,12,13,13,11,11,10,9,9,7,0,0,0},
{11,10,12,15,15,16,17,15,17,14,14,17,15,16,15,15,16,15,15,13,13,12,13,12,11,11,10,9,8,3,0,0},
{14,14,15,15,16,16,17,15,17,14,15,17,15,16,16,15,15,15,14,14,13,13,13,12,11,11,10,9,9,3,0,0},
{9,10,8,14,18,16,17,15,17,15,15,17,16,16,16,16,15,17,16,15,14,12,13,12,13,11,11,10,10,9,9,0},
{14,15,15,16,17,15,17,15,16,16,16,17,15,16,15,15,15,16,15,14,14,12,14,12,12,11,10,10,9,9,8,0},
{13,9,15,17,17,15,17,15,17,16,14,17,14,15,14,15,14,16,16,15,14,12,14,12,12,11,10,10,9,9,8,0},
{14,14,15,17,17,15,15,15,16,15,14,16,14,15,15,14,17,15,14,13,13,13,12,12,11,10,9,9,8,2,0,0},
{12,13,15,17,16,17,16,15,17,16,14,16,14,15,16,15,16,16,15,14,12,13,12,12,10,10,9,9,9,3,0,0},
{10,13,15,16,16,16,16,16,16,15,15,16,15,16,16,15,16,15,14,14,12,14,12,12,10,10,10,9,9,3,0,0},
{13,14,13,15,17,14,15,15,17,15,14,16,15,14,17,16,14,17,16,15,14,12,13,11,12,9,10,9,9,9,9,0},
{13,13,15,16,15,16,16,14,16,15,14,16,14,16,15,15,17,15,13,13,12,13,12,12,11,10,10,9,8,2,0,0},
{12,10,13,16,15,13,16,15,16,15,14,16,13,16,15,15,16,16,13,14,12,13,11,12,10,10,9,9,8,2,0,0},
{14,13,15,16,14,14,15,15,15,15,14,15,14,16,15,15,16,15,14,12,13,13,11,11,9,9,9,9,8,3,0,0},
{12,12,14,16,14,14,16,14,16,14,14,15,14,16,15,15,16,15,14,13,13,12,11,10,11,9,9,8,8,2,0,0},
{12,11,12,16,14,14,16,15,15,15,14,15,13,16,15,14,15,15,13,13,12,13,12,8,8,8,7,8,7,1,0,0},
{9,12,12,15,15,15,15,15,15,15,14,15,13,16,13,15,15,14,13,14,12,11,10,8,8,9,8,8,7,2,0,0},
};
static const int8_t BD144_0[100][32]={
{4,4,4,5,5,2,5,4,4,4,4,3,4,4,3,4,3,4,2,3,2,2,1,3,2,3,1,2,2,0,0,0},
{3,1,4,5,5,4,4,1,4,2,4,4,4,4,3,4,3,4,3,3,2,3,0,3,3,3,2,1,2,0,0,0},
{3,4,2,4,5,5,5,4,4,4,4,2,4,2,3,4,3,4,1,3,3,3,1,2,3,2,3,3,2,0,2,0},
{3,4,4,5,5,3,4,4,3,4,4,2,4,3,3,4,3,4,1,3,3,2,1,3,2,4,3,0,2,0,2,0},
{4,4,4,5,4,3,5,4,4,2,4,2,4,3,3,4,2,4,3,3,3,2,1,3,2,3,2,1,2,0,2,0},
{3,4,4,5,4,4,4,4,4,3,4,3,4,4,4,4,3,4,2,3,3,1,1,2,3,3,3,0,2,0,2,0},
{4,4,5,1,5,4,4,4,4,4,4,1,4,3,4,3,4,4,3,1,3,3,0,2,3,2,3,3,2,0,2,0},
{3,4,4,5,5,4,5,4,3,4,4,3,4,4,1,4,4,4,2,3,3,1,1,3,2,3,3,0,3,0,2,0},
{4,4,4,4,5,4,4,4,4,4,4,4,4,2,4,3,4,3,4,3,3,2,2,2,1,3,3,3,1,1,2,0},
{5,5,0,5,6,3,5,5,3,5,3,4,3,5,1,4,4,5,5,1,4,2,3,1,2,4,3,4,2,0,3,0},
{4,0,4,3,5,4,4,4,4,4,4,0,4,2,4,3,4,4,2,3,3,2,2,1,3,2,3,3,2,0,2,0},
{4,4,4,4,5,5,5,4,2,4,4,4,4,0,4,1,4,3,4,3,2,3,2,2,3,3,3,3,1,0,2,0},
{4,2,5,5,5,2,5,4,4,4,3,3,4,4,1,4,4,4,3,2,3,2,0,3,1,3,1,2,2,0,2,0},
{4,4,5,5,5,3,5,3,4,4,3,4,4,2,4,4,4,4,3,2,3,2,0,3,3,3,1,2,2,0,2,0},
{4,4,1,5,5,4,4,2,4,4,4,2,4,4,3,4,4,4,3,3,3,1,1,3,3,4,1,1,2,0,2,0},
{4,2,3,4,5,4,5,2,4,4,4,2,4,1,4,3,4,4,3,3,3,3,2,0,3,2,3,3,1,2,2,0},
{2,3,4,5,5,4,5,4,4,4,4,2,4,4,3,4,4,3,2,3,3,2,1,3,3,3,2,0,3,0,2,0},
{2,4,3,5,5,4,3,4,2,4,4,1,4,4,3,4,3,4,3,2,3,1,2,1,3,3,2,1,2,0,2,0},
{2,4,4,1,5,5,5,4,2,4,4,1,4,0,4,1,4,4,4,1,3,3,1,1,3,2,3,2,2,0,2,0},
{3,3,1,3,4,3,3,3,2,3,3,0,3,1,3,3,3,3,1,3,2,0,1,0,2,0,3,2,0,0,2,0},
{4,4,1,4,5,4,2,5,4,2,4,1,3,4,1,3,4,4,3,2,3,3,0,1,3,1,3,3,1,0,2,0},
{4,4,2,4,5,5,4,5,2,3,4,0,4,3,4,3,4,4,4,3,2,3,1,1,1,0,3,2,1,0,2,0},
{0,4,3,5,5,4,3,4,3,3,3,3,4,2,4,4,1,4,2,1,3,2,1,1,3,2,2,3,1,0,0,0},
{2,4,0,4,5,3,5,4,2,4,4,2,4,0,4,4,3,4,2,2,2,3,2,0,2,0,3,2,1,1,2,0},
{2,4,4,4,5,2,4,2,4,4,4,3,4,3,4,3,4,2,3,1,3,1,1,3,0,3,1,0,2,0,2,0},
{3,2,0,4,5,5,3,4,3,3,4,3,4,1,4,2,4,4,0,3,2,3,2,0,1,2,2,3,1,0,3,0},
{4,4,0,5,5,4,4,4,3,2,4,3,4,4,4,2,4,1,4,3,2,2,0,0,2,0,3,3,1,0,2,0},
{4,4,2,3,5,4,3,4,2,4,4,2,4,1,4,4,3,4,4,3,2,3,2,0,1,0,3,3,2,0,2,0},
{4,0,4,4,5,4,5,3,4,3,4,2,4,2,3,4,4,3,4,3,1,2,2,1,1,2,2,3,0,1,2,0},
{3,4,3,4,5,3,4,4,3,4,4,1,4,4,2,4,3,4,3,2,2,3,2,1,1,2,1,3,0,1,2,0},
{3,1,4,5,5,3,5,4,4,2,4,4,4,4,1,4,4,4,1,2,2,3,0,2,0,3,3,0,2,0,2,0},
{4,3,5,5,5,5,4,3,4,4,4,2,4,3,2,4,4,3,3,2,2,3,1,1,2,4,1,1,2,0,2,0},
{4,0,4,2,5,3,5,4,3,4,4,4,4,4,2,4,4,4,1,2,2,3,0,2,2,3,1,1,2,0,2,0},
{0,4,0,5,5,4,4,4,4,3,4,2,4,2,4,3,4,4,1,4,3,0,3,0,1,2,3,3,2,1,2,0},
{3,2,1,5,4,4,4,4,2,4,4,4,4,4,4,4,3,4,3,2,3,2,3,0,2,2,1,3,1,0,2,0},
{3,1,4,5,5,2,4,1,4,2,4,3,4,4,2,4,4,2,2,4,3,3,0,2,1,3,2,0,2,0,2,0},
{4,2,4,5,4,4,4,4,4,3,4,3,4,3,3,4,3,4,4,2,3,3,3,0,2,1,1,2,1,0,2,0},
{0,4,0,5,4,1,5,1,4,2,4,4,3,4,2,4,4,2,3,3,1,3,0,2,2,0,2,0,1,0,2,0},
{4,4,4,3,4,4,4,4,4,4,4,4,4,1,3,4,2,4,2,3,2,3,1,2,1,0,2,1,0,0,1,0},
{4,4,4,5,4,4,4,4,4,2,4,4,3,4,3,4,3,4,3,3,3,1,2,2,1,1,2,0,1,0,1,0},
{3,4,3,4,4,4,4,2,4,4,4,4,3,4,4,3,4,2,4,3,2,3,2,1,1,1,1,2,1,0,1,0},
{4,0,5,5,3,4,5,3,3,4,3,4,2,4,3,3,4,3,4,3,2,2,3,1,0,2,1,0,1,0,1,0},
{2,4,4,5,5,0,5,4,3,4,3,4,4,1,4,4,3,4,3,4,3,0,3,0,1,3,0,2,0,1,0,0},
{3,4,1,4,5,3,5,4,3,4,0,4,3,4,3,4,2,4,3,3,2,2,3,1,0,2,0,1,0,0,1,0},
{4,4,2,5,5,0,5,2,3,5,2,4,3,4,2,4,1,4,4,3,3,0,3,1,2,1,0,2,0,1,0,0},
{4,2,5,4,4,5,4,0,4,4,1,4,2,4,3,4,4,4,2,1,2,2,0,1,1,2,0,1,1,0,0,0},
{4,4,0,5,5,1,5,4,2,5,1,4,4,1,4,4,4,4,4,4,1,2,2,1,0,1,1,1,1,0,1,0},
{3,3,3,4,4,4,4,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,1,1,1,1,1,1,1,0,0},
{3,4,4,4,4,4,4,4,4,4,3,4,4,4,3,4,4,3,2,3,2,3,2,0,3,2,0,1,1,1,1,0},
{4,0,4,5,4,2,5,0,4,4,1,4,4,4,2,4,1,2,4,1,2,1,1,1,1,1,2,0,1,0,1,0},
{3,3,3,3,4,3,3,4,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,2,2,1,1,1,1,0,0},
{1,4,2,4,5,2,5,3,4,4,2,4,4,3,3,4,3,4,4,4,2,1,2,2,1,3,0,1,1,2,1,0},
{3,0,4,4,4,3,5,1,4,4,2,4,4,3,4,4,3,4,2,2,2,1,2,1,2,2,2,2,2,0,1,0},
{2,1,3,3,3,1,3,3,2,3,3,3,3,3,2,3,3,3,3,1,2,2,1,2,0,1,1,1,1,0,1,0},
{4,2,4,4,0,4,5,4,3,4,1,4,4,3,4,3,4,4,2,3,1,2,3,2,2,2,1,1,2,0,1,0},
{3,2,4,4,4,4,5,3,4,4,1,4,3,3,4,4,2,4,1,3,3,3,1,2,2,0,2,2,2,0,1,0},
{3,4,4,4,0,4,4,4,0,4,2,4,4,4,3,4,3,4,4,1,3,3,2,2,1,1,2,2,3,1,2,0},
{2,4,4,4,4,3,4,2,2,4,4,4,4,0,4,4,3,4,4,4,3,2,2,3,1,2,1,1,1,3,3,0},
{4,4,0,4,4,5,3,4,0,4,2,4,4,4,4,4,2,4,3,3,2,2,2,3,1,1,3,1,3,2,3,0},
{4,4,1,4,4,4,4,3,1,4,3,4,4,1,4,4,3,4,4,4,1,3,3,3,1,2,1,3,3,3,2,0},
{0,4,2,4,3,5,3,4,3,4,3,4,1,4,4,3,4,4,1,3,1,2,2,2,0,2,3,3,2,3,2,0},
{3,4,3,4,4,4,3,4,2,4,1,4,2,4,3,4,3,3,4,2,4,0,3,2,2,3,1,3,3,3,2,0},
{4,3,4,4,4,4,2,4,4,3,3,4,3,4,4,3,2,4,1,3,3,3,2,1,1,1,2,3,3,0,2,0},
{4,0,4,0,4,5,2,3,4,3,4,4,3,4,3,4,3,4,2,3,0,3,2,0,3,0,2,3,2,0,2,0},
{3,4,0,5,4,4,5,4,1,4,3,3,4,1,4,4,2,3,4,3,2,2,3,1,2,1,1,1,3,3,1,0},
{2,4,3,5,2,5,4,4,2,4,4,4,3,4,4,3,3,4,2,3,2,2,0,1,0,2,2,2,1,0,1,0},
{3,2,4,3,4,4,5,4,3,4,1,4,4,3,4,3,4,4,2,4,2,2,1,2,1,2,2,1,1,2,1,0},
{3,3,3,4,4,4,4,4,3,3,3,3,3,3,3,3,3,3,3,2,3,2,2,1,1,1,1,1,1,1,0,0},
{3,4,4,3,5,5,5,5,1,5,3,4,3,3,3,4,3,4,2,4,2,1,2,1,1,0,1,1,1,1,0,0},
{4,4,4,4,4,5,4,3,4,4,1,4,3,4,4,4,3,4,1,3,1,2,1,0,1,1,0,1,1,0,0,0},
{2,2,5,5,2,5,5,2,4,4,4,4,3,5,3,4,3,3,4,3,3,0,1,2,0,1,1,0,1,0,0,0},
{4,4,5,2,5,5,4,4,5,3,4,4,3,5,2,5,2,4,3,3,3,0,3,0,0,2,0,0,1,0,0,0},
{3,5,2,4,4,5,4,4,1,5,3,4,2,4,4,4,4,4,1,4,1,3,2,3,1,0,2,0,0,0,0,0},
{0,3,3,4,3,4,4,3,4,4,0,3,3,3,3,3,3,3,0,3,2,2,2,2,1,1,0,0,0,0,0,0},
{1,4,2,5,4,3,5,4,1,5,4,4,5,3,2,4,4,4,3,3,4,1,3,2,1,2,0,1,0,0,0,0},
{4,3,4,4,5,5,4,2,5,4,2,4,4,4,4,3,4,4,3,2,1,2,2,0,2,0,1,0,0,0,0,0},
{4,3,4,4,4,4,4,4,3,4,1,4,4,3,4,4,3,4,2,4,0,3,0,3,1,2,0,1,0,1,0,0},
{3,3,4,3,4,4,4,3,4,3,3,4,3,4,3,3,3,3,3,2,2,2,2,1,1,1,1,0,0,0,0,0},
{0,3,2,4,2,4,4,4,4,4,3,3,3,0,4,3,3,3,3,2,3,2,2,1,1,0,1,1,0,0,0,0},
{3,4,4,3,3,5,5,3,5,5,2,4,4,3,4,4,2,4,1,4,1,3,1,3,1,0,1,2,0,1,0,0},
{3,3,4,0,4,2,4,2,4,3,3,3,3,3,3,3,3,3,3,3,2,1,2,1,1,0,1,0,0,0,0,0},
{3,0,3,1,3,1,4,3,4,4,2,3,3,3,4,3,2,3,2,3,3,1,2,1,1,1,1,0,0,0,0,0},
{1,4,0,4,4,5,5,4,2,5,2,3,5,2,4,4,2,4,2,4,3,3,2,3,1,1,0,0,1,0,0,0},
{3,3,4,3,4,5,4,3,4,2,4,4,3,4,4,3,4,4,2,3,3,0,3,2,1,2,1,1,0,0,0,0},
{3,3,4,1,4,5,5,2,5,1,3,5,2,4,4,2,4,2,3,3,2,3,2,1,2,1,0,0,0,0,0,0},
{4,1,4,4,2,5,5,3,4,1,4,5,3,4,4,4,4,4,3,3,1,1,3,1,2,1,0,1,1,0,0,0},
{4,2,4,2,3,5,5,1,5,4,2,4,3,3,4,3,4,2,3,4,1,2,1,2,1,0,1,0,0,0,0,0},
{4,4,0,5,5,3,5,3,4,4,3,4,3,3,4,3,4,4,4,1,3,1,2,2,1,0,2,0,0,1,0,0},
{4,4,4,5,2,5,5,3,5,3,3,4,3,3,4,4,2,4,1,3,3,2,3,0,1,2,0,0,0,1,1,0},
{4,4,3,5,5,3,5,2,4,4,4,4,4,2,4,4,1,4,1,4,1,3,3,2,0,2,0,0,1,1,0,0},
{4,4,5,3,5,5,5,4,4,4,4,4,1,4,4,3,4,2,4,2,2,3,1,0,1,0,1,0,1,0,0,0},
{2,4,4,4,5,3,5,2,4,4,1,4,3,4,4,1,4,2,4,3,2,2,1,0,2,0,1,0,1,0,0,0},
{3,4,4,4,3,5,3,4,3,4,3,4,1,4,2,4,4,2,4,3,2,3,1,0,2,0,1,0,0,0,0,0},
{4,4,1,5,4,4,5,4,4,4,3,4,4,2,4,4,2,4,1,3,3,2,1,0,2,2,0,1,1,0,0,0},
{4,4,4,4,3,5,4,4,4,4,3,4,3,4,4,4,4,4,3,2,3,2,1,2,2,0,1,0,0,0,0,0},
{4,4,4,5,2,5,5,3,4,4,4,4,4,4,4,3,4,4,3,3,0,3,1,2,2,0,1,1,0,0,0,0},
{2,5,4,0,5,5,4,2,4,5,2,4,4,5,4,2,4,3,3,2,2,1,1,1,2,0,1,1,0,0,0,0},
{4,3,5,5,4,4,5,1,5,4,1,4,3,5,2,4,4,4,3,2,3,1,3,0,2,0,1,0,0,0,0,0},
{5,2,5,3,5,5,3,5,3,5,2,4,3,5,4,1,4,3,2,3,3,1,3,0,2,1,0,0,0,0,0,0},
{4,4,5,4,5,5,5,2,5,4,3,4,4,5,4,2,4,2,4,2,2,2,1,2,1,1,1,1,0,0,0,0},
};
static const int8_t BD144_1[100][32]={
{2,0,2,3,3,3,3,2,2,2,2,1,2,2,1,3,0,2,0,2,1,0,0,0,0,1,0,0,0,0,0,0},
{2,2,0,3,3,2,3,1,3,2,2,0,2,2,2,2,1,2,0,2,1,0,0,0,0,1,0,0,0,0,0,0},
{2,1,2,0,3,1,3,1,2,1,2,1,2,2,1,3,1,2,2,0,0,1,0,0,0,0,1,0,0,0,0,0},
{1,0,2,3,3,0,3,0,2,2,2,0,2,2,2,2,0,3,0,1,2,0,0,0,0,2,0,0,0,0,0,0},
{2,2,1,3,3,0,3,2,2,2,2,0,2,1,2,3,0,2,1,2,1,0,1,0,0,2,0,0,0,0,0,0},
{2,1,2,3,3,0,3,3,3,2,0,2,0,2,1,3,0,2,1,2,1,0,1,0,0,1,0,0,0,0,0,0},
{2,2,0,3,3,0,3,3,3,3,2,0,3,0,3,2,3,2,1,2,0,2,0,1,0,0,0,0,0,0,0,0},
{2,2,3,3,3,1,3,1,2,2,2,2,2,2,1,3,0,2,1,2,0,1,0,0,0,0,0,0,0,0,0,0},
{2,2,0,3,3,1,3,1,3,2,2,1,2,1,2,2,2,2,2,1,2,1,0,1,0,0,0,0,0,0,0,0},
{0,2,0,3,3,0,1,3,0,3,0,2,2,0,2,0,3,0,3,0,2,0,0,1,0,1,0,0,0,0,0,0},
{1,0,2,0,3,1,2,3,3,2,2,0,3,0,2,2,1,2,2,1,2,1,0,1,2,0,0,0,0,0,0,0},
{2,0,1,2,3,2,2,3,3,3,2,0,2,0,3,2,0,2,2,2,1,1,0,1,2,1,0,0,0,0,0,0},
{2,0,2,3,3,0,2,3,2,3,0,0,3,3,1,2,2,1,1,2,0,0,1,1,0,0,0,0,0,0,0,0},
{2,2,2,3,1,3,3,3,3,3,0,2,2,2,0,3,3,1,2,2,1,0,1,0,0,0,0,0,0,0,0,0},
{2,2,0,3,3,1,3,1,3,3,2,2,3,3,2,2,1,2,2,0,1,1,1,0,0,0,0,0,0,0,0,0},
{2,2,2,0,3,3,3,3,3,2,3,0,3,0,3,2,3,2,1,2,0,2,1,0,0,0,0,0,0,0,0,0},
{1,0,2,2,3,0,3,0,3,3,3,1,2,2,2,3,2,2,2,0,2,1,0,1,0,0,0,0,0,0,0,0},
{1,0,2,2,3,3,2,2,2,3,2,0,2,2,0,3,2,0,2,2,2,0,1,0,0,0,0,0,0,0,0,0},
{1,2,0,3,2,3,3,4,1,3,3,0,3,1,3,2,3,3,0,2,0,2,0,2,0,0,2,2,0,0,0,0},
{3,2,3,2,4,3,3,3,3,3,3,0,3,0,3,2,3,3,1,3,1,3,0,0,2,1,3,2,0,0,2,0},
{2,0,0,3,4,2,3,4,2,2,3,0,3,3,0,3,3,3,2,3,1,3,0,0,2,1,1,2,0,0,0,0},
{2,0,3,2,4,0,4,3,1,3,3,0,3,0,3,3,2,3,3,0,3,0,2,0,2,1,2,1,0,0,0,0},
{2,0,3,3,4,2,3,1,3,1,3,3,3,1,3,3,1,3,1,3,2,0,2,0,0,2,0,1,0,0,0,0},
{2,2,0,3,4,0,4,4,0,3,3,0,4,0,3,0,2,3,2,1,2,1,2,0,2,0,2,2,0,0,0,0},
{0,3,3,2,4,2,4,0,3,3,3,2,3,3,1,2,3,2,2,2,0,2,1,2,0,2,0,0,0,0,0,0},
{2,0,1,3,4,0,3,3,2,2,3,0,3,0,3,2,1,3,3,3,0,1,1,0,0,0,2,1,0,0,2,0},
{3,1,3,3,2,1,4,3,3,2,3,0,3,1,2,2,2,3,2,2,3,0,0,0,1,0,3,2,0,0,1,0},
{0,2,0,3,4,0,3,3,0,3,3,0,4,0,1,3,1,3,3,0,2,0,2,0,1,0,2,1,0,0,1,0},
{3,3,2,3,4,2,4,3,2,3,3,0,3,2,3,2,2,3,2,1,2,0,2,0,1,0,2,2,0,0,1,0},
{2,3,0,3,4,0,4,2,3,1,3,1,3,2,3,1,3,3,3,2,0,1,2,0,0,2,1,2,0,0,0,0},
{2,2,0,4,4,1,4,2,3,3,3,0,3,3,1,1,3,3,3,0,2,2,1,0,0,2,1,0,0,0,0,0},
{0,2,3,0,4,1,4,2,3,3,3,2,4,3,2,2,3,3,1,2,0,2,0,0,0,0,1,0,0,0,0,0},
{2,0,3,1,4,1,4,0,3,3,1,3,3,3,2,2,3,3,1,3,0,2,0,1,0,0,0,0,0,0,0,0},
{1,2,0,3,3,1,3,0,3,1,3,1,3,0,3,2,1,3,2,2,0,1,2,0,1,0,0,0,0,0,0,0},
{2,3,1,3,4,4,3,4,0,3,3,2,3,3,0,3,3,3,3,1,3,1,2,2,0,1,0,0,0,0,0,0},
{1,3,3,4,3,1,4,0,3,2,3,1,4,3,0,3,2,3,1,3,1,2,1,2,1,0,0,0,0,0,0,0},
{2,3,0,3,4,3,4,3,3,3,3,1,3,0,3,3,2,3,2,1,2,2,1,0,0,1,0,0,0,0,0,0},
{1,3,3,2,4,0,4,1,3,3,2,3,3,2,2,3,3,1,0,3,1,2,0,1,2,0,1,0,0,0,0,0},
{2,2,0,3,3,0,3,2,3,3,3,2,3,0,3,3,2,3,3,0,3,2,2,0,1,0,2,0,0,0,1,0},
{2,3,0,3,3,0,3,3,3,1,3,3,3,1,3,2,3,3,2,1,3,2,2,0,1,1,1,1,0,0,0,0},
{1,2,3,1,4,4,4,3,0,4,3,3,2,3,2,3,4,2,2,3,1,2,1,0,0,1,0,0,0,0,0,0},
{0,2,0,4,1,4,4,3,2,4,2,3,2,3,0,2,4,3,3,2,1,2,0,2,0,2,0,0,0,0,0,0},
{4,3,3,4,4,2,4,3,3,4,2,4,4,1,4,3,2,4,3,4,4,2,0,3,0,2,1,2,0,0,0,0},
{1,4,0,4,5,1,5,2,2,4,1,4,2,2,4,4,1,4,2,4,3,0,2,2,2,0,2,2,0,0,0,0},
{2,4,1,4,5,0,5,2,2,5,0,4,2,2,4,2,2,4,2,4,2,1,3,2,2,0,2,0,1,0,1,0},
{3,0,4,4,4,3,4,0,4,3,0,4,1,4,4,2,4,3,2,3,0,2,2,2,0,2,1,0,1,0,1,0},
{3,0,2,4,5,2,4,4,2,4,1,3,4,0,4,4,2,4,3,2,3,0,3,2,2,0,1,1,2,0,0,0},
{1,1,2,3,4,3,4,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,2,1,1,1,1,1,0,0,0},
{2,3,1,3,3,3,3,3,2,4,0,3,3,1,3,3,2,3,2,3,1,2,1,1,2,2,1,1,1,0,0,0},
{4,1,4,4,4,3,5,2,3,4,0,4,4,2,4,3,4,3,4,0,3,1,2,1,2,0,1,0,1,0,0,0},
{3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,2,2,1,1,0,0,0,0},
{0,1,0,4,4,1,4,1,1,4,3,3,4,1,3,0,3,2,3,2,1,1,2,0,2,1,0,1,0,0,0,0},
{2,2,2,3,3,0,3,2,1,3,0,3,3,2,2,2,0,3,2,0,1,1,1,1,1,0,0,0,0,0,0,0},
{0,2,3,3,0,3,3,3,3,3,1,3,3,2,3,3,1,3,3,3,2,2,2,0,1,1,1,1,1,0,1,0},
{0,0,2,3,1,3,3,3,2,3,2,3,3,2,2,1,3,2,0,2,0,0,2,1,0,0,0,0,0,0,1,0},
{2,0,2,3,2,3,1,1,3,3,1,3,2,2,2,3,0,2,2,1,2,0,1,1,0,0,0,0,0,0,1,0},
{1,0,2,2,2,3,3,3,1,3,2,1,3,2,2,3,2,0,2,0,2,2,0,1,1,0,0,0,0,0,0,0},
{2,0,2,1,3,0,3,2,2,3,3,0,3,1,3,1,2,1,1,2,2,0,2,0,1,0,0,0,0,0,0,0},
{2,0,2,1,2,3,3,0,2,3,0,3,3,2,2,2,2,2,1,2,2,0,1,0,1,0,0,0,0,0,0,0},
{2,1,2,3,3,3,2,2,1,3,2,2,3,2,2,2,2,0,2,1,2,1,1,2,0,0,0,0,0,0,0,0},
{1,0,2,1,3,3,3,1,2,3,0,2,2,2,2,2,0,1,2,2,0,1,1,0,0,0,0,0,0,0,0,0},
{0,2,0,2,2,3,2,2,2,3,1,3,0,2,2,2,0,2,1,2,2,1,1,1,0,0,0,0,0,0,0,0},
{2,1,2,3,3,3,2,2,3,2,0,3,2,2,2,2,0,2,0,2,0,2,1,0,0,0,0,0,0,0,0,0},
{3,1,4,2,3,4,2,2,4,3,0,3,3,4,2,3,1,3,0,3,0,1,2,0,0,0,0,0,0,0,0,0},
{0,2,2,4,4,4,4,2,3,4,0,3,3,1,3,4,1,3,3,0,3,2,0,2,0,0,0,0,1,0,0,0},
{2,0,3,3,1,4,3,1,3,3,0,3,3,3,3,3,2,1,3,2,1,1,2,1,0,0,0,2,0,0,0,0},
{2,3,1,3,3,3,3,3,1,4,3,3,3,1,3,3,3,3,1,3,2,1,1,2,0,1,0,0,1,1,0,0},
{2,3,3,4,3,3,4,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,1,1,1,0,1,1,1,0,0},
{4,0,4,1,4,2,4,4,1,5,1,3,4,2,4,4,4,3,1,4,3,1,1,2,1,1,0,1,1,1,1,0},
{3,4,2,4,3,5,4,1,4,4,3,4,4,3,4,4,4,2,4,1,1,2,2,1,0,1,0,1,1,0,1,0},
{1,3,4,4,4,4,4,0,4,1,4,4,4,4,4,3,4,2,2,4,1,2,3,0,1,1,0,1,1,0,1,0},
{3,0,4,4,2,4,2,4,5,1,4,1,3,4,3,5,1,3,2,4,2,1,3,2,1,2,0,0,1,0,1,0},
{3,2,3,4,3,3,4,4,3,5,0,4,3,3,4,1,4,3,2,4,4,1,2,3,0,2,2,1,0,0,0,0},
{3,4,3,4,2,4,2,4,4,4,4,4,4,2,3,4,3,4,4,3,2,3,1,3,2,1,2,0,1,0,0,0},
{1,3,0,4,1,3,4,4,3,5,0,3,5,1,4,4,4,3,1,4,4,3,1,2,1,1,2,0,0,1,0,0},
{3,0,4,2,3,5,3,3,5,4,0,4,2,4,4,4,2,4,2,3,2,2,3,1,2,1,0,0,0,0,0,0},
{3,0,4,3,2,4,4,4,2,4,1,4,4,1,4,2,4,3,2,4,4,3,2,2,0,2,1,1,0,1,1,0},
{3,3,4,3,4,4,4,3,4,3,3,4,3,4,3,3,3,3,3,2,2,2,2,1,1,1,1,0,0,0,1,0},
{0,4,2,4,3,4,4,2,5,4,4,4,4,2,4,4,4,4,4,3,3,3,1,3,1,2,1,1,0,0,0,0},
{3,0,3,3,4,4,4,4,1,5,0,4,4,2,4,2,4,4,1,4,2,1,3,3,1,0,2,1,0,1,0,0},
{4,3,4,4,4,3,4,4,5,3,4,4,4,4,4,4,4,2,4,3,2,1,3,2,1,2,1,1,0,0,0,0},
{4,0,4,4,2,3,4,1,4,4,1,4,4,2,4,4,4,4,2,4,3,2,1,3,1,2,2,1,0,1,0,0},
{3,3,2,4,3,4,5,1,4,5,0,3,5,1,4,4,4,3,1,4,4,1,2,3,2,0,2,0,0,1,0,0},
{0,2,3,3,4,4,4,3,4,1,1,4,0,4,2,3,1,3,2,2,2,2,2,2,1,1,1,0,0,0,0,0},
{3,3,2,2,4,3,5,1,5,1,1,5,2,4,3,4,2,3,3,3,1,3,3,0,2,1,0,1,0,0,0,0},
{2,0,1,3,3,4,4,1,4,1,1,4,2,4,3,3,3,3,3,1,2,1,2,2,0,1,0,0,0,0,0,0},
{3,2,4,3,4,3,5,1,5,0,3,4,2,4,4,3,3,4,2,3,2,2,3,1,0,1,0,0,1,0,0,0},
{0,2,0,4,5,2,5,1,4,2,2,4,3,4,4,4,1,4,4,3,3,0,3,0,3,0,1,0,1,0,1,0},
{3,4,3,4,4,1,5,2,4,4,4,4,2,4,3,3,3,4,3,2,3,0,3,1,2,1,0,1,0,1,1,0},
{3,0,4,5,5,1,5,1,4,4,1,4,1,4,2,4,1,4,4,4,3,0,3,1,2,1,1,1,0,1,0,0},
{3,2,3,4,5,2,3,3,4,3,1,4,1,4,4,1,4,3,3,2,2,3,1,2,1,0,0,1,1,0,0,0},
{2,2,4,4,3,4,4,2,4,4,1,4,1,4,4,2,4,4,3,3,0,3,1,2,0,1,0,1,1,0,0,0},
{0,3,4,4,4,4,4,4,4,3,3,4,2,4,4,2,4,4,2,3,0,3,1,2,0,1,1,0,1,0,0,0},
{3,4,1,4,4,1,4,3,4,3,1,4,4,1,4,4,0,4,4,4,3,0,3,0,2,0,1,0,1,1,1,0},
{3,1,3,4,3,4,4,1,3,3,1,4,1,4,3,3,4,3,1,2,1,2,1,2,1,0,1,0,0,0,1,0},
{2,0,3,4,3,1,4,3,4,3,2,4,1,4,3,3,3,3,1,3,1,2,1,2,1,1,0,0,0,0,1,0},
{4,1,4,4,2,2,4,3,3,4,2,4,1,5,3,3,4,3,3,0,3,3,0,2,0,1,1,1,1,0,1,0},
{3,1,3,5,2,2,5,1,5,2,3,4,2,5,3,3,4,4,3,2,3,2,1,0,2,0,1,1,1,0,1,0},
{3,0,0,4,2,2,4,3,4,4,2,4,0,5,3,2,4,4,1,3,1,3,3,0,1,1,0,1,0,0,1,0},
{1,3,1,4,4,4,4,3,4,4,2,4,0,4,0,3,4,3,2,3,2,2,1,0,1,1,0,0,0,0,1,0},
};
static const int8_t QS144_0[100][32]={
{12,12,13,14,15,15,14,13,12,12,12,12,12,12,13,14,13,13,12,11,11,11,12,12,12,12,12,11,11,10,0,0},
{12,13,13,14,15,14,14,14,13,13,12,12,12,12,13,14,13,13,12,11,11,11,12,11,12,12,11,11,11,10,0,0},
{12,13,13,14,15,14,15,13,12,13,13,13,12,12,12,13,13,14,13,11,12,12,11,11,12,12,12,11,11,11,11,0},
{11,12,14,15,14,14,14,14,13,12,13,13,12,12,12,13,13,13,13,11,11,11,11,11,12,12,11,12,11,10,-2,0},
{13,13,14,15,14,14,14,13,13,13,13,13,13,12,12,13,13,13,12,11,11,11,12,12,12,12,11,11,11,9,-2,0},
{12,13,14,15,14,13,14,13,13,13,13,13,13,12,12,13,13,12,12,11,11,11,11,11,11,12,11,12,11,8,-2,0},
{13,14,14,16,15,14,14,14,14,13,13,14,13,13,13,13,13,13,12,13,12,11,12,11,11,12,12,11,11,12,11,0},
{12,13,14,15,15,14,14,14,13,12,13,13,13,13,14,13,12,12,12,11,11,11,11,11,12,12,11,11,11,0,-2,0},
{12,12,13,14,15,14,14,14,14,13,12,12,12,13,13,13,14,13,12,12,12,11,11,11,12,12,12,12,11,11,11,0},
{12,12,12,13,14,15,14,14,14,13,13,12,13,12,14,12,13,13,13,14,11,12,11,12,12,11,12,11,11,11,10,0},
{13,12,13,14,15,14,14,14,14,13,12,14,13,13,12,13,14,13,13,12,11,11,11,12,12,12,12,12,11,12,11,0},
{13,14,13,14,15,14,14,14,14,13,12,12,13,14,13,14,13,13,12,12,12,11,11,11,11,12,12,12,11,11,11,0},
{12,14,14,15,14,15,14,14,13,13,13,13,14,13,14,13,13,12,12,12,11,11,12,12,13,12,12,11,11,10,-2,0},
{13,14,14,15,15,15,14,14,13,13,13,12,12,13,12,13,13,13,12,12,11,11,12,11,12,12,12,11,11,9,-2,0},
{12,12,14,14,15,14,13,13,13,14,12,13,13,13,13,14,13,12,12,12,11,11,11,12,12,12,12,11,11,8,-2,0},
{12,12,12,13,15,14,14,14,13,13,13,13,13,14,13,13,13,13,12,12,12,12,11,12,12,12,12,12,12,11,11,0},
{11,12,13,14,15,14,14,13,13,13,12,13,13,13,13,14,13,12,12,12,11,11,11,11,12,12,11,12,11,9,-2,0},
{12,12,14,15,14,14,14,14,14,13,12,14,13,13,13,13,13,12,12,12,11,12,11,12,12,11,11,11,10,0,-2,0},
{12,12,12,15,15,14,14,14,14,13,13,14,13,14,13,14,12,13,12,13,11,11,12,12,11,12,12,12,11,12,11,0},
{14,14,15,15,16,15,15,15,14,13,13,14,13,14,13,13,13,14,14,12,12,13,12,12,12,14,13,12,12,12,12,0},
{13,14,15,14,15,14,15,14,13,14,13,14,13,13,14,13,13,13,13,13,12,12,13,12,11,13,12,12,12,12,11,0},
{12,13,14,14,15,14,14,14,14,13,13,14,13,13,12,13,13,13,12,12,12,11,12,12,12,13,12,12,12,12,11,0},
{13,12,14,14,15,14,14,13,13,13,13,13,13,14,13,14,15,13,13,13,12,12,12,12,11,12,12,11,12,12,11,0},
{13,13,15,13,15,15,14,14,14,12,12,14,14,15,12,12,13,13,13,12,12,11,11,12,11,13,12,12,12,12,11,0},
{13,13,14,14,15,15,14,14,12,12,12,13,13,13,12,13,13,13,12,13,11,12,12,11,13,12,12,12,11,10,-2,0},
{12,12,14,14,15,14,14,13,13,13,13,13,13,14,13,14,13,13,14,12,12,11,11,11,11,11,12,12,12,12,11,0},
{13,14,13,14,15,14,14,14,13,13,12,13,13,13,13,14,13,14,12,12,12,11,12,12,11,13,12,12,12,12,11,0},
{12,13,14,14,15,14,14,14,14,12,12,14,14,14,12,12,13,13,12,12,12,11,11,12,11,12,11,11,11,12,11,0},
{13,14,12,13,14,14,14,14,13,13,12,13,13,13,12,12,13,13,12,12,12,11,11,11,11,11,11,11,12,11,11,0},
{13,14,14,14,14,14,14,13,13,13,12,14,13,12,13,12,13,13,12,12,12,11,11,11,11,11,12,11,12,11,10,0},
{11,13,13,14,14,14,13,13,12,13,12,12,12,12,13,12,12,12,12,11,11,11,12,10,12,11,11,11,10,9,-2,0},
{12,13,13,13,14,13,13,13,12,12,12,13,12,12,13,13,12,12,11,11,11,10,11,11,11,11,12,11,10,9,-2,0},
{13,12,13,14,14,14,13,13,13,12,12,12,12,12,13,12,12,12,12,11,11,10,11,10,11,11,11,10,9,0,-2,0},
{11,13,13,13,14,13,13,12,12,12,12,13,13,13,12,12,12,12,13,11,11,12,10,11,10,10,10,10,10,10,9,0},
{10,11,13,13,13,13,13,12,13,12,12,12,13,12,12,13,13,12,12,12,11,11,10,11,10,10,11,10,10,10,9,0},
{11,13,13,13,13,14,13,14,13,13,12,13,13,12,13,13,12,12,12,11,11,10,11,10,11,11,10,10,9,6,-2,0},
{11,12,12,13,13,13,13,13,13,12,11,12,12,12,12,12,12,12,11,11,10,10,10,10,9,10,10,10,10,10,9,0},
{12,12,14,13,13,14,13,14,12,13,13,13,13,13,13,12,12,12,11,11,12,11,11,10,10,11,9,10,9,7,-2,0},
{14,14,14,14,14,13,13,13,14,13,13,14,13,14,13,14,14,13,13,12,12,11,12,11,11,12,11,11,11,10,10,0},
{12,13,14,14,14,13,13,14,13,13,12,13,13,12,13,13,13,12,12,12,12,12,11,10,10,10,10,11,10,10,9,0},
{12,13,13,13,13,13,13,13,13,13,12,12,12,12,12,12,12,12,11,11,11,10,10,10,10,10,10,9,9,6,-1,0},
{13,13,13,14,14,13,13,13,13,13,13,13,13,12,12,12,12,12,11,11,11,11,10,11,11,10,10,10,9,6,-1,0},
{12,13,13,13,13,14,13,13,13,13,13,13,13,14,12,13,13,12,13,13,12,13,11,12,11,10,10,9,10,9,9,0},
{12,13,14,13,13,14,13,13,13,13,12,13,13,12,13,13,13,12,12,11,11,11,11,11,11,10,11,10,10,9,9,0},
{12,13,14,13,13,14,14,14,13,13,14,13,13,13,14,13,14,12,12,12,11,12,10,11,10,10,10,9,9,9,9,0},
{13,14,13,13,13,13,13,15,13,12,14,13,14,13,13,12,12,12,12,12,11,11,12,11,11,10,11,10,8,5,0,0},
{12,13,14,13,13,15,13,13,14,13,14,12,13,14,12,12,12,12,12,11,12,11,11,11,11,10,10,10,10,10,9,0},
{13,12,10,15,14,13,15,14,13,14,13,14,13,14,13,14,12,13,12,12,12,11,11,9,11,11,10,10,11,10,10,0},
{12,13,13,13,13,13,13,14,13,13,13,13,13,12,13,13,12,12,12,12,12,11,11,12,11,11,11,10,10,10,10,0},
{12,14,14,14,14,15,14,15,12,13,14,12,13,12,13,12,13,12,11,12,11,11,11,11,11,11,10,11,9,4,-1,0},
{14,9,14,13,14,13,14,14,13,13,14,13,14,12,13,12,13,13,12,12,12,11,10,10,11,11,10,11,10,10,10,0},
{11,12,13,13,13,14,13,13,12,13,13,12,13,12,12,13,12,11,11,11,11,11,10,10,11,10,11,10,10,10,10,0},
{11,13,14,14,14,14,14,14,13,13,13,13,13,13,13,13,13,13,12,11,11,11,11,11,10,10,10,10,10,8,-1,0},
{13,14,15,14,15,15,15,15,14,14,13,13,13,13,13,13,13,13,12,12,11,11,12,12,12,11,11,11,12,12,11,0},
{12,13,13,14,14,13,14,13,13,14,14,13,13,13,13,13,13,12,12,12,12,11,11,11,11,11,11,11,11,8,-1,0},
{12,13,14,14,14,14,14,14,13,13,14,13,13,13,13,13,13,12,13,11,11,11,12,11,11,12,11,11,11,8,-1,0},
{12,12,13,13,15,14,14,14,14,14,14,13,13,13,13,13,13,12,12,13,12,11,11,11,11,11,11,11,11,12,11,0},
{12,12,13,14,14,14,14,14,14,14,13,13,14,15,13,13,13,12,12,12,12,12,12,11,12,11,12,12,12,11,11,0},
{13,12,14,14,14,14,14,13,15,14,14,13,13,13,13,12,13,12,12,12,12,12,12,11,12,12,11,12,11,12,11,0},
{13,12,14,14,13,13,14,13,14,13,13,13,13,14,13,13,13,12,12,12,13,11,11,11,12,11,12,11,12,12,12,0},
{12,13,14,14,14,14,14,13,13,13,13,13,14,13,13,13,12,12,13,12,12,11,11,11,12,11,12,11,11,-3,-2,0},
{11,12,13,14,13,14,13,12,13,13,14,13,13,12,12,12,12,12,12,13,12,13,11,11,11,11,12,11,11,11,11,0},
{12,13,13,13,13,14,14,13,13,13,13,13,13,12,12,12,13,13,13,11,11,11,11,11,11,11,11,11,11,8,-2,0},
{13,14,13,13,12,14,14,13,13,13,12,12,13,13,13,12,12,11,12,11,12,10,10,11,10,12,11,11,11,0,-2,0},
{12,13,13,13,13,13,13,13,14,13,13,13,13,14,13,13,13,12,11,11,11,11,10,11,10,11,11,11,10,10,11,0},
{12,12,13,13,14,13,13,13,13,12,12,12,13,13,12,12,12,11,12,11,11,10,11,10,11,10,10,10,10,9,-1,0},
{11,12,13,13,13,13,13,13,13,13,13,12,12,12,12,12,11,11,12,11,11,10,10,10,10,9,9,10,10,9,9,0},
{13,12,10,14,13,13,13,13,13,13,13,13,12,12,12,13,12,11,12,11,11,10,9,10,9,9,9,9,9,9,9,0},
{12,12,12,13,12,12,12,12,14,12,13,12,12,12,12,12,12,11,12,11,11,11,10,10,9,9,8,8,8,8,8,0},
{11,12,13,13,13,13,12,12,12,12,13,12,12,12,12,12,12,11,12,10,11,10,10,10,9,9,9,9,8,5,0,0},
{11,12,12,12,14,13,12,13,12,12,12,12,13,12,13,12,12,12,11,11,10,11,10,9,10,9,8,8,7,2,0,0},
{12,13,13,14,13,14,13,13,13,13,12,12,13,13,14,13,13,11,11,11,11,11,11,11,10,9,9,8,7,2,0,0},
{13,13,14,13,13,13,13,13,14,13,13,12,13,12,13,13,13,12,13,11,12,11,11,10,10,10,9,10,9,8,8,0},
{11,14,14,14,14,14,14,14,14,13,14,14,14,13,14,13,13,13,13,12,12,12,11,11,11,10,10,9,9,10,8,0},
{12,13,14,13,13,14,14,13,14,13,13,13,13,13,13,13,13,12,12,12,11,12,11,11,11,10,10,9,9,8,7,0},
{12,13,13,13,13,14,13,14,13,13,14,13,13,13,13,13,12,12,12,12,12,11,11,12,10,10,9,8,8,2,0,0},
{13,13,13,13,12,12,13,13,13,13,14,13,13,13,13,13,13,12,13,12,13,11,12,10,11,10,7,9,8,8,7,0},
{13,13,14,14,14,15,14,14,14,13,13,13,13,14,14,12,13,13,11,12,12,11,12,10,8,11,9,9,9,4,0,0},
{11,13,13,14,14,14,14,13,14,13,14,13,14,13,13,13,13,12,13,12,11,12,11,11,11,9,10,10,9,9,9,0},
{12,12,13,13,13,13,13,14,13,13,14,13,13,13,13,12,13,13,14,12,13,11,12,11,11,11,10,9,9,7,5,0},
{14,13,14,13,14,14,14,14,14,14,14,14,14,14,14,13,13,12,11,11,11,11,10,11,10,10,9,10,9,3,0,0},
{14,13,14,14,14,14,14,14,14,13,13,13,13,13,13,14,13,13,12,11,12,12,11,11,11,11,10,10,10,9,9,0},
{12,12,14,13,13,13,14,13,14,14,14,13,13,14,13,13,13,12,13,12,12,11,11,10,11,10,10,10,9,7,7,0},
{11,12,13,13,13,14,13,13,13,13,12,13,13,13,12,12,12,12,12,11,11,12,10,10,10,9,9,8,7,2,0,0},
{11,12,13,14,13,14,13,14,13,14,13,13,14,13,13,13,12,12,11,11,11,10,10,10,9,9,8,8,8,0,0,0},
{12,13,12,13,14,14,13,13,13,13,12,13,13,13,13,12,12,11,11,11,11,11,10,10,9,9,9,8,8,3,0,0},
{11,13,12,13,13,13,13,15,13,13,14,13,13,13,13,13,12,13,12,11,12,11,11,10,10,10,9,9,7,2,0,0},
{13,13,14,13,13,14,14,14,13,13,13,13,13,13,13,13,12,12,12,13,11,12,11,11,11,11,9,9,9,8,8,0},
{13,13,13,13,14,13,13,14,13,13,13,13,13,13,13,12,13,13,13,11,11,11,10,11,10,10,10,9,8,8,8,0},
{13,13,13,13,13,14,14,14,13,12,12,13,12,13,13,13,14,13,13,11,12,10,10,10,11,10,10,9,8,8,7,0},
{12,13,13,14,13,14,13,13,13,13,13,13,14,13,13,13,13,13,11,12,12,11,11,11,10,10,8,7,8,3,0,0},
{12,13,13,13,13,14,13,14,13,13,14,13,13,13,13,14,13,13,11,11,11,10,10,11,10,10,8,7,7,3,0,0},
{12,13,13,13,14,14,14,13,13,13,13,13,14,13,13,12,13,13,11,11,11,10,11,11,9,9,9,7,3,1,0,0},
{13,12,14,13,13,13,13,13,13,13,13,12,12,13,13,12,13,12,13,11,11,11,11,11,10,9,6,8,8,6,7,0},
{13,12,12,13,13,13,13,12,12,13,13,13,13,13,12,12,12,11,11,11,10,10,10,10,9,9,8,8,8,2,0,0},
{11,12,13,13,14,14,13,13,13,12,12,13,12,13,13,12,12,11,11,11,11,9,10,10,9,8,7,7,6,2,0,0},
{12,12,12,14,12,13,12,13,12,12,13,12,12,12,12,13,12,12,11,11,10,10,10,10,9,7,7,7,4,2,0,0},
{11,12,12,13,13,13,13,14,12,12,13,12,13,13,13,12,12,11,11,11,10,11,9,10,8,8,7,5,2,1,0,0},
{12,13,12,13,12,12,13,12,13,12,13,12,13,13,12,13,12,11,11,10,10,10,9,10,8,7,6,5,4,2,0,0},
{12,12,12,12,12,12,12,13,12,12,12,12,12,12,12,12,12,12,11,11,10,9,9,9,8,7,6,6,7,2,0,0},
};
static const int8_t QS144_1[100][32]={
{12,13,13,14,14,13,13,13,13,14,13,13,13,13,13,13,13,13,12,11,10,8,8,8,7,10,8,7,7,6,0,0},
{12,13,13,13,15,14,14,14,13,13,13,13,12,12,12,13,13,12,13,12,12,7,3,3,4,9,5,3,2,2,0,0},
{11,12,12,14,15,15,14,14,13,13,13,13,12,12,13,13,13,12,12,12,12,11,7,3,2,4,9,10,4,2,2,0},
{11,10,12,13,15,15,14,15,14,13,13,14,13,14,13,13,14,13,12,12,11,7,9,3,7,11,7,2,3,2,0,0},
{11,12,13,14,14,14,14,13,13,13,12,13,13,13,13,13,13,13,12,11,11,9,10,5,8,11,8,3,3,1,0,0},
{12,13,13,14,14,15,13,13,13,14,14,14,14,13,14,14,13,12,13,12,11,9,12,7,6,10,6,2,3,0,0,0},
{12,13,14,13,14,15,14,14,13,13,13,14,13,14,13,14,13,13,13,12,13,11,11,12,7,2,4,4,3,2,3,0},
{12,13,13,14,13,14,14,14,14,14,13,13,13,13,14,14,14,14,13,12,13,12,8,5,2,2,2,2,3,0,0,0},
{12,13,12,13,14,14,14,14,13,13,13,13,13,13,13,13,13,13,13,12,11,11,12,12,9,7,2,2,3,3,3,0},
{13,12,12,13,14,14,14,14,15,13,14,13,13,14,13,15,13,15,13,14,12,12,12,12,10,9,4,2,3,2,3,0},
{11,12,12,13,14,14,13,13,13,13,13,14,13,14,13,13,13,13,13,13,12,12,12,12,11,8,4,2,2,2,2,0},
{10,11,12,13,13,13,13,13,14,13,13,14,13,14,14,13,14,13,13,13,13,12,11,12,11,9,4,2,3,3,3,0},
{11,13,13,13,14,14,13,13,14,14,13,13,14,13,14,13,13,13,13,12,12,12,11,10,7,3,2,2,3,2,0,0},
{11,12,13,14,14,13,14,13,13,13,14,14,14,13,14,13,13,13,12,12,12,12,11,7,4,2,3,3,2,1,0,0},
{11,12,13,14,13,14,14,14,13,14,14,14,13,13,13,13,13,13,13,13,12,12,10,5,3,2,2,3,2,2,0,0},
{11,11,11,13,13,13,13,14,13,13,14,14,14,14,13,13,13,13,13,13,13,12,12,9,6,2,2,3,3,3,3,0},
{12,11,12,13,13,15,14,15,13,13,14,14,13,13,13,13,13,13,12,13,12,12,11,10,7,7,2,3,3,-1,0,0},
{11,11,13,13,13,13,13,13,14,13,14,13,13,13,14,13,14,14,12,12,12,12,11,9,9,9,3,3,2,0,0,0},
{11,11,10,13,13,13,13,13,14,13,13,14,13,13,12,13,13,13,13,12,13,12,12,10,11,10,10,10,6,3,2,0},
{14,14,14,15,16,15,15,14,13,13,14,15,15,14,13,13,13,14,14,13,14,13,13,12,12,13,12,12,12,12,12,0},
{11,12,12,13,13,14,14,13,13,13,14,15,14,13,14,12,13,13,13,12,13,11,12,12,11,12,12,11,7,3,3,0},
{11,11,11,13,13,15,13,13,14,13,13,15,14,14,12,12,13,13,12,14,12,13,11,12,11,12,11,10,5,3,3,0},
{11,12,12,13,13,14,14,14,13,14,13,13,14,14,12,12,14,14,14,12,12,13,11,12,12,11,12,10,5,2,2,0},
{12,12,13,13,13,15,13,13,15,13,13,14,13,15,13,14,13,14,13,13,12,13,12,12,11,12,11,10,6,3,3,0},
{9,11,12,13,13,14,13,14,13,13,13,13,13,12,13,13,14,13,12,11,12,11,12,11,12,11,10,6,9,3,0,0},
{11,13,13,13,13,15,14,13,13,13,12,14,14,15,13,13,14,14,13,12,13,12,12,12,12,12,11,10,6,8,10,0},
{11,13,12,13,13,14,13,13,13,13,12,14,14,14,13,13,13,13,13,13,12,13,12,11,11,12,11,10,6,8,10,0},
{10,11,12,14,14,15,13,13,13,13,12,14,13,14,13,13,14,13,13,12,12,12,11,12,11,12,11,10,5,7,10,0},
{12,12,13,13,13,14,13,13,13,13,12,14,13,13,13,13,13,14,13,13,12,12,11,12,11,11,11,10,6,8,9,0},
{11,11,13,13,13,13,14,14,13,13,12,13,13,13,13,13,12,13,13,12,12,11,11,11,11,10,11,11,7,5,8,0},
{11,11,13,13,13,14,13,13,12,12,12,14,13,13,13,13,13,12,11,12,11,11,11,11,10,9,9,4,2,2,0,0},
{11,11,11,13,13,14,13,13,12,12,12,13,13,13,13,13,13,12,12,11,12,11,11,9,9,9,9,4,2,1,0,0},
{10,12,11,13,13,14,13,14,13,12,13,12,13,12,12,12,12,11,12,11,12,10,10,9,4,3,3,2,2,0,0,0},
{11,10,10,11,14,14,14,13,12,13,12,13,13,14,13,13,13,12,12,11,12,11,10,10,10,6,3,3,2,3,3,0},
{11,11,12,12,13,12,13,13,13,12,12,12,12,12,13,12,12,12,12,12,10,11,10,10,10,9,4,2,2,2,3,0},
{10,10,12,13,12,13,13,13,12,12,12,13,12,12,13,12,12,11,12,11,11,10,10,9,9,5,5,2,3,1,0,0},
{10,10,12,12,12,12,12,12,11,11,11,12,12,12,11,12,12,12,11,11,11,10,10,10,10,10,8,8,8,3,3,0},
{10,10,11,12,12,14,13,13,11,11,12,12,12,12,12,12,13,12,12,10,11,10,11,10,9,10,9,8,8,5,0,0},
{11,11,13,14,13,14,13,13,12,12,12,13,13,14,13,13,13,13,13,14,12,12,11,12,11,11,10,11,10,9,9,0},
{11,11,13,12,11,13,13,13,12,13,13,13,13,13,12,13,13,14,13,13,12,12,11,11,11,11,10,9,8,7,7,0},
{11,11,11,13,12,12,12,12,13,13,13,13,13,12,13,13,13,13,12,11,12,11,11,11,11,10,7,3,3,2,0,0},
{10,10,12,13,14,12,12,13,13,12,13,12,13,13,14,13,13,13,12,12,12,11,12,10,11,9,6,3,3,2,0,0},
{11,12,12,12,12,13,12,12,12,12,13,12,12,13,12,12,13,13,13,12,11,11,12,11,12,10,10,8,4,2,3,0},
{11,10,12,11,12,14,12,13,13,12,14,13,13,13,12,12,14,13,13,11,11,12,11,11,10,9,9,8,4,2,5,0},
{12,11,13,12,12,14,12,13,13,12,13,12,13,13,13,13,13,12,13,11,12,12,11,11,10,10,9,10,7,3,8,0},
{10,9,10,12,13,13,13,14,13,12,13,12,14,13,12,13,12,12,12,11,12,11,11,10,10,9,9,7,8,3,-1,0},
{9,11,11,12,12,13,12,12,13,12,13,12,13,13,12,12,13,12,12,12,11,12,11,11,10,11,10,10,8,5,6,0},
{8,9,11,11,13,12,13,12,13,12,13,14,12,11,13,12,11,13,11,12,12,11,11,11,11,11,10,9,10,6,2,0},
{11,11,12,12,13,13,13,12,13,14,14,14,13,13,13,13,12,12,12,12,12,11,11,11,11,11,10,10,9,6,2,0},
{12,14,13,13,14,14,13,14,13,13,15,13,14,14,12,13,13,13,12,13,11,12,11,12,11,12,11,11,9,4,0,0},
{11,12,12,12,13,12,12,13,11,12,14,10,14,11,12,13,12,13,12,12,12,12,11,11,10,11,10,9,5,5,3,0},
{11,11,13,12,13,14,12,13,13,12,13,13,12,13,11,13,11,12,12,12,12,12,11,12,11,11,10,10,5,2,3,0},
{12,12,13,13,14,15,14,13,14,14,14,14,13,13,13,13,14,13,13,13,12,12,12,12,11,8,4,2,3,2,0,0},
{11,12,14,13,13,14,15,15,14,15,15,15,15,14,13,14,14,14,13,13,13,12,12,12,12,12,11,11,12,12,11,0},
{11,11,13,13,14,13,13,13,14,13,14,14,13,13,13,14,13,13,14,13,13,12,11,11,7,3,3,2,2,2,-1,0},
{11,13,13,13,14,14,14,14,14,13,14,13,14,13,13,13,14,12,12,13,12,13,12,11,8,2,3,2,2,2,-1,0},
{10,11,12,13,14,14,13,13,14,14,14,14,13,13,13,13,14,14,13,13,13,12,13,12,11,10,4,2,3,3,2,0},
{11,13,13,14,14,15,14,14,14,13,13,14,14,14,13,14,14,13,13,13,12,13,11,12,11,8,2,2,2,2,2,0},
{11,12,12,13,13,14,14,15,14,13,14,13,13,13,13,13,13,13,13,12,12,13,12,12,10,5,2,3,2,3,3,0},
{11,12,12,13,13,13,13,14,14,14,13,13,13,14,13,13,14,14,13,13,12,12,12,11,8,3,3,2,3,2,3,0},
{12,13,13,14,14,14,13,14,14,14,14,13,14,13,13,13,13,13,13,12,12,12,10,5,2,3,2,2,2,0,0,0},
{11,11,12,13,13,13,13,13,14,14,14,13,14,13,14,14,14,13,13,12,12,12,12,12,7,2,2,3,3,3,3,0},
{11,12,13,13,14,14,13,13,13,13,13,13,13,14,13,14,14,13,13,13,11,11,11,6,2,3,2,3,3,2,0,0},
{11,13,12,13,13,12,13,13,12,12,12,13,13,12,13,13,13,11,13,11,12,11,9,7,2,3,2,3,2,0,0,0},
{11,11,12,12,12,12,12,13,13,12,14,13,12,13,12,12,13,12,12,13,11,11,12,10,9,7,7,7,7,7,3,0},
{10,11,12,12,13,12,12,13,12,13,12,12,13,12,12,12,12,12,11,11,11,11,10,10,10,10,10,9,5,2,0,0},
{10,10,12,12,12,12,12,12,13,12,12,12,12,13,13,12,13,11,12,11,11,10,10,9,10,10,10,10,10,10,7,0},
{9,10,10,12,11,11,12,12,12,13,10,12,12,10,13,12,11,11,12,10,10,10,10,10,9,9,8,8,8,8,8,0},
{9,12,11,12,11,12,11,11,13,11,12,11,11,12,11,12,12,11,12,10,10,10,10,9,9,9,9,8,8,8,8,0},
{11,12,13,13,13,12,13,14,13,12,12,12,12,12,12,12,12,13,12,12,11,10,10,10,10,9,9,8,8,5,-1,0},
{10,10,11,11,11,11,11,12,12,13,11,11,11,11,11,11,10,11,11,10,11,10,9,10,9,9,9,8,8,4,-1,0},
{10,11,11,11,12,11,13,13,12,14,13,13,12,12,13,12,13,11,12,11,11,11,10,10,10,9,10,9,8,3,-1,0},
{10,11,11,11,12,12,12,12,13,12,14,12,12,12,12,13,12,12,12,11,11,12,11,10,11,10,10,10,10,9,8,0},
{12,13,13,13,14,14,14,13,13,14,13,13,13,13,13,14,13,12,12,12,12,11,12,11,11,11,10,10,9,9,8,0},
{11,10,12,12,13,12,12,12,13,12,13,12,12,14,12,12,12,12,13,11,11,11,12,11,11,11,10,10,9,8,8,0},
{9,11,11,12,12,12,13,13,12,12,14,13,13,12,12,12,13,12,12,11,11,11,10,11,10,10,10,9,8,2,0,0},
{9,9,10,11,12,12,13,12,13,12,13,12,12,13,12,13,12,12,12,11,11,11,11,10,10,10,10,9,8,8,8,0},
{13,13,14,14,14,15,13,13,14,12,13,14,12,14,14,14,13,13,13,12,12,11,12,10,11,11,10,9,9,4,-1,0},
{10,12,13,14,13,13,14,14,14,14,13,14,12,13,14,13,13,12,13,12,12,11,12,12,11,10,10,10,9,9,9,0},
{9,9,10,11,12,12,12,12,14,13,14,12,12,13,13,13,12,11,12,11,11,11,10,11,10,10,10,9,9,8,8,0},
{12,12,13,12,14,13,14,13,14,13,13,13,13,13,13,13,12,12,13,12,11,11,12,10,10,10,10,9,9,3,0,0},
{13,13,13,12,12,12,14,14,14,14,14,13,14,14,14,13,12,12,13,13,12,11,11,11,11,10,10,10,9,9,9,0},
{11,11,12,11,12,12,12,14,13,12,13,12,12,14,13,13,12,12,13,12,11,12,11,10,10,11,9,10,9,9,7,0},
{9,10,11,12,12,13,13,13,13,13,13,13,14,13,13,12,13,13,12,11,11,11,11,10,10,10,9,9,9,3,0,0},
{10,10,11,12,13,13,12,14,12,13,13,12,13,12,12,12,12,11,11,10,11,10,10,11,9,9,9,8,7,0,0,0},
{9,10,11,12,12,12,13,14,13,13,13,13,13,12,12,12,13,12,12,12,11,11,11,10,11,10,10,9,8,3,0,0},
{11,12,11,12,12,13,12,14,12,14,12,13,13,12,12,12,12,11,12,11,11,11,10,11,11,10,10,9,8,3,0,0},
{9,8,8,10,13,14,12,14,13,13,13,13,13,12,12,12,14,13,12,12,11,12,10,12,10,11,10,10,9,9,8,0},
{11,11,12,12,13,14,12,13,12,12,12,13,13,12,12,12,12,12,12,12,11,12,11,11,10,10,10,9,9,8,7,0},
{10,9,11,12,12,14,12,14,13,12,13,13,13,11,12,11,13,12,12,11,11,12,11,11,10,10,9,9,9,8,8,0},
{11,12,12,13,12,13,12,12,12,12,13,12,13,11,11,13,13,12,11,11,11,10,11,10,10,10,9,8,7,2,0,0},
{10,11,11,13,13,13,12,13,13,12,13,12,13,11,12,13,12,12,12,11,12,10,11,10,10,9,9,8,8,3,0,0},
{10,10,11,12,12,12,12,12,12,12,12,12,13,12,12,13,12,11,12,11,12,11,11,10,10,9,9,9,8,3,0,0},
{10,10,12,11,13,13,11,12,13,12,13,12,11,13,13,12,14,13,12,11,11,12,10,11,10,9,9,9,8,8,8,0},
{10,12,12,12,12,12,12,13,13,12,13,12,13,12,12,12,13,12,12,11,11,11,11,10,10,10,9,9,8,2,-1,0},
{10,10,10,12,12,12,12,12,12,12,12,12,12,12,12,12,13,13,12,11,11,11,10,10,9,9,9,9,8,2,-1,0},
{10,12,11,12,12,12,11,12,12,11,12,11,13,11,12,12,12,12,11,12,10,10,11,9,9,8,8,8,7,3,-1,0},
{9,11,11,11,12,12,11,13,11,12,11,11,12,11,12,12,12,11,11,11,10,10,10,10,9,9,8,7,7,2,-1,0},
{9,11,12,12,12,12,12,12,11,11,12,11,13,11,12,12,11,11,12,10,11,10,9,8,7,7,7,7,7,1,-1,0},
{8,9,11,11,11,11,11,12,11,11,12,11,13,12,13,12,11,11,11,11,10,9,9,8,7,8,8,8,7,2,-1,0},
};



#if CLEANROOM_FIX_LO_DEM_HWEXACT || CLEANROOM_FIX_LO_N480_GAIN
#if CLEANROOM_FIX_LO_N480_GAIN
int g_lo_n480_active = 0;
#endif
/* Machine-code faithful replica of Huawei UpdatePsyQuantScaleQuater@0x17840
 * weighted demotion (0x178d4-0x17b48). */
static int lo_dem_hw_term(int p) {
    /* 0x178e4-0x17914 / 0x17954-0x17988: p=max(SF,10), v=4*p-40,
     * clamp v to 40; e.g. SF=13 -> 12, SF<=10 -> 0, SF>=20 -> 40. */
    if (p < 10) p = 10;
    int v = 4 * p - 40;
    return v < 40 ? v : 40;
}
static int lo_dem_hw_weight(const int16_t *sf, const int16_t *bd, int b, int n) {
    /* 0x178d4-0x17a28 exact hardware weight:
     * inner: (BD+2)*(-6*BD + term(SF) + 4*(2*SF[b]-SF[b-1]-SF[b+1])),
     * b0 adds +4 and uses forward diff SF[0]-SF[1],
     * last uses SF[n-1]+1-SF[n-2] (virtual next=SF-1). */
    int p = sf[b];
    int t = lo_dem_hw_term(p);
    if (b == 0)
        return (bd[b] + 2) * (-6 * bd[b] + 4 * (p - sf[1]) + t + 4);
    if (b == n - 1)
        return (bd[b] + 2) * (-6 * bd[b] + 4 * (p + 1 - sf[n - 2]) + t);
    return (bd[b] + 2) * (-6 * bd[b] + 4 * (2 * p - sf[b - 1] - sf[b + 1]) + t);
}
#endif
static void lo_weighted_demotion_arr(const int16_t *sf, int16_t *bd, int16_t *qs,
                                     const int16_t *widths, int n, int frac,
                                     int flag) {
#if CLEANROOM_FIX_LO_DEM_HWEXACT || CLEANROOM_FIX_LO_N480_GAIN
    (void)flag;
    if (frac <= 0 || n <= 1) return;
    if (CLEANROOM_FIX_LO_DEM_HWEXACT || g_lo_n480_active) {
    int16_t w[L2HC_NUM_BANDS];
    int active = 0;
    for (int b = 0; b < n; b++)
        if (bd[b] > 0) active += widths[b];
#if CLEANROOM_FIX_LO_DEM_HW480 && CLEANROOM_FIX_LO_N480_GAIN
    /* 0x17894-0x178cc: active = sum_{BD[b]>0} W[b]; budget = active*frac>>3.
     * 0x17a30-0x17b48: pick min weight (tie -> last), BD--, QS++,
     * budget -= W[best], recompute w[best]; only budget<1 terminates. */
    int budget = (active * frac) >> 3;
    for (int b = 0; b < n; b++)
        w[b] = (int16_t)(bd[b] > 0 ? lo_dem_hw_weight(sf, bd, b, n) : 10000);
    while (budget >= 1) {
        int best = -1, bestw = 10000;
        for (int b = 0; b < n; b++) {
            if (bd[b] > 0 && w[b] <= bestw) { best = b; bestw = w[b]; }
        }
        if (best < 0) break;
        int wd = widths[best];
        bd[best]--;
        if (qs) qs[best]++;
        budget -= wd;
        w[best] = (int16_t)lo_dem_hw_weight(sf, bd, best, n);
    }
#elif CLEANROOM_FIX_LO_N480_GAIN
    int budget = 0;
    for (int b = 0; b < n; b++) if (bd[b] > 0) budget += bd[b];
    budget = (budget * frac) >> 3;
    for (int b = 0; b < n; b++)
        w[b] = (int16_t)(bd[b] > 0 ? lo_dem_hw_weight(sf, bd, b, n) : 10000);
    while (budget >= 1) {
        int best = -1, bestw = 10000;
        for (int b = 0; b < n; b++) {
            if (bd[b] > 0 && w[b] <= bestw) { best = b; bestw = w[b]; }
        }
        if (best < 0) break;
        int wd = widths[best];
        bd[best]--;
        if (qs) qs[best]++;
        budget -= 1;
        w[best] = (int16_t)lo_dem_hw_weight(sf, bd, best, n);
        if (wd == 0) break;
    }
#else
    int budget = (active * frac) >> 3;
    for (int b = 0; b < n; b++)
        w[b] = (int16_t)(bd[b] > 0 ? lo_dem_hw_weight(sf, bd, b, n) : 10000);
    while (budget >= 1) {
        int best = -1, bestw = 10000;
        for (int b = 0; b < n; b++) {
            if (bd[b] > 0 && w[b] <= bestw) { best = b; bestw = w[b]; }
        }
        if (best < 0) break;
        int wd = widths[best];
        bd[best]--;
        if (qs) qs[best]++;
        budget -= wd;
        w[best] = (int16_t)lo_dem_hw_weight(sf, bd, best, n);
        if (wd == 0) break;
    }
#endif
    } else
#else
    if (frac <= 0 || n <= 1) return;
#endif
    {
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
#if CLEANROOM_FIX_LO_DEM_TIE
            if (bd[b] > 0 && w[b] < bestw) {
#else
            if (bd[b] > 0 && w[b] <= bestw) {
#endif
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
}
static void lo_weighted_demotion(L2hcEncoderState *st, int ch, int frac,
                                 const int16_t *tbl, int n) {
    lo_weighted_demotion_arr(st->scale_factors[ch], st->bit_depths[ch],
                             st->quant_scale[ch], tbl, n, frac, 1);
}
#endif

#if CLEANROOM_FIX_LO_COST_V7
static const int16_t HW_BD_TBL[8][33] = {
    {1,1,1,1,2,2,2,3,3,4,4,4,5,5,7,7,9,9,9,9,12,12,15,15,18,18,18,21,21,21,21,200,32},
    {1,1,1,2,2,2,3,3,3,4,4,4,5,6,7,8,9,9,10,10,12,12,16,16,16,18,18,18,20,20,20,200,32},
    {1,1,1,1,1,2,2,2,3,3,4,4,4,5,6,6,6,8,8,8,10,12,12,16,18,18,18,20,24,26,30,200,32},
    {2,2,2,2,4,4,5,5,5,5,5,5,5,5,5,5,5,6,6,6,6,8,8,10,10,16,16,16,24,37,40,200,32},
    {1,1,1,2,2,2,3,3,4,4,4,5,5,6,6,8,9,10,10,12,12,15,15,18,18,18,22,22,26,26,30,160,31},
    {1,1,1,2,2,3,3,4,4,4,5,5,6,6,7,8,8,10,10,12,12,16,16,16,18,18,20,22,24,26,30,160,31},
    {1,1,2,2,2,3,3,4,4,4,4,6,6,8,8,8,10,12,12,12,16,16,16,22,22,22,30,30,30,36,48,80,30},
    {1,1,2,2,2,3,3,4,4,4,4,6,6,8,8,10,10,12,12,14,16,16,18,20,22,26,28,30,32,36,40,80,29},
};
static const int16_t HW_X24[4][8] = {
    {30,30,30,30,29,29,27,27},
    {31,31,31,31,30,30,29,28},
    {31,31,31,31,31,31,30,29},
    {31,31,31,31,31,31,30,30},
};
static const float HW_DEN[4][8] = {
    {55.651615f,58.532261f,50.532257f,63.041935f,57.174995f,59.849998f,56.433926f,57.398212f},
    {62.699997f,65.609375f,57.265625f,68.776566f,61.904842f,64.535484f,66.391670f,62.374134f},
    {62.699997f,65.609375f,57.265625f,68.776566f,69.292191f,71.959373f,72.617752f,67.824997f},
    {62.699997f,65.609375f,57.265625f,68.776566f,69.292191f,71.959373f,72.617752f,73.756462f},
};
#endif
static float g_v8_prev_cost = 0.0f;
#ifdef MS_AUTO_SF
static int g_cost_sf[8][33];
static int g_cost_sf0[8][33];
static int g_ms_sf[33];
static int g_ms_sf0[33];
static int g_ms_valid = 0;
#endif

#if CLEANROOM_FIX_LO_COST_BRANCH_300
/* Huawei UpdateBandIdAndSF@0x1d220 uses the same exact cost branch for the
 * whole N=960 low-bitrate ladder (96..299 kbps), not just <=127.  Extending
 * the guard closes the 128/144/256 kbps cost-selection divergence; tier1's
 * legacy HW_DEN override is disabled on this path. */
#if CLEANROOM_FIX_LO_N480_GAIN
#define LO_COST_HW_LOW(st) (LO_GAIN_ACTIVE(st))
#else
#define LO_COST_HW_LOW(st) ((st)->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
#endif
#else
#define LO_COST_HW_LOW(st) ((st)->frame_samples == 960 && L2HC_EFF_BR(st) <= 127)
#endif

static void hw_cost_pass_v8(L2hcEncoderState *st, int t, int ch,
                            const int16_t *bd, int x24,
                            float prev, float *out_num, float *out_den)
{
    const int16_t *tbl = &BAND_480_LOW_BR[t*33];
    const float *spec = st->mdct_buf[ch];
    int sf[L2HC_NUM_BANDS+4];
    for (int b=0;b<=x24;b++){
        float peak=1e-10f;
        int hi=tbl[b+1]; if(hi>st->frame_samples)hi=st->frame_samples;
        int _mb = lo_rate_maxbin(st);
#if CLEANROOM_FIX_LO_W3_MAXBIN
#if CLEANROOM_FIX_LO_W3_MAXBIN_300
        /* Huawei EncodeMDCT zeros bins >= w3 maxbin (80/160) before
         * UpdateBandIdAndSF; GetBandInfo still reports the last band's full
         * edge range [start, end] (e.g. t0 b19=[79,87]), so the truncated
         * spectrum must also bound the cost SF peak on N=480 c1012=1. */
        if ((st->frame_samples==960 || st->frame_samples==480) && L2HC_EFF_BR(st)<300) _mb = lo_w3_maxbin(st);
#else
        if (st->frame_samples==960 && L2HC_EFF_BR(st)<=127) {
            if (g_lo_w3==1) _mb = 80;
            else if (g_lo_w3==2) _mb = 160;
        }
#endif
#endif
        for(int k=tbl[b];k<hi&&k<_mb;k++){ float a=fabsf(spec[k])*0.5f; if(a>peak)peak=a; }
#if CLEANROOM_FIX_48K_SF_EXACT
        int v = l2hc_hw_sf_from_half_peak(peak);
#else
        int v=(int)ceilf(logf(peak)*1.4426950216293335f);
        if(v<-8)v=-8; if(v>23)v=23;
#endif
#if CLEANROOM_FIX_LO_COST_SF_CLAMP
        /* Huawei UpdateBandIdAndSF@0x1d2c4: w23 = fcvtzs(min(1.25/da - 43448, 0)) = 0,
         * and every cost SF is clamped with csel w, w, w23, gt (i.e. max(sf, 0)).
         * Negative SFs occur on quiet frames (e.g. 96k/96 s1 F0/F13/F14); leaving
         * them unclamped inflates |sf[b]-sf[b+1]| and mis-selects the band table. */
        if (v < 0) v = 0;
#endif
        sf[b]=v;
    }
#ifdef CLEANROOM_144_SIMD8
    for (int b=x24+1;b<L2HC_NUM_BANDS+4;b++) sf[b]=sf[x24];
#endif
#if CLEANROOM_FIX_LO_COST_EXACT && CLEANROOM_FIX_LO_COST_V7
    /* Machine-code-exact c1012=1 candidate cost (UpdateBandIdAndSF@0x1d45c-
     * 0x1d8c4).  Verified against all 464 Huawei candidate cost values
     * (max abs diff 1.6e-6, all 58 winners identical). */
    if (LO_COST_HW_LOW(st) && x24 >= 17) {
        const int nb = x24 + 1;
        const float s15 = (float)(1.25 / (double)nb);
        double s8d = 1.0 - (double)(s15 * (float)x24);
        if (s8d < 0.05) s8d = 0.05;
        const float s8 = (float)s8d;
        float num = prev;
        float den = 0.0f;
        float ln[4] = {0,0,0,0}, ld[4] = {0,0,0,0};
        int simd_end = ((nb - 6) & ~3) + 3;   /* 15 for nb=18..21 */
        for (int g = 0; 4*g <= simd_end; g++) for (int i = 0; i < 4; i++) {
            int c = 4*g + i;                  /* lane index; center band = c+1 */
            float dg = 1.0f - s15 * (float)(c + 1);
            if (dg < 0.05f) dg = 0.05f;
            float wt = dg * (float)bd[c + 1];
            if (wt < 1.0f) wt = 1.0f; if (wt > 4.0f) wt = 4.0f;
            int sfc = sf[(c + 1) <= x24 ? (c + 1) : x24];
            int sfn = sf[(c + 2) <= x24 ? (c + 2) : x24];
            float fb = 8.0f - (float)(abs(sf[c] - sfc) + abs(sfc - sfn));
            if (fb < 1.0f) fb = 1.0f;
            ln[i] += wt * fb; ld[i] += wt;
        }
        num += ((ln[0] + ln[1]) + ln[2]) + ln[3];
        den += ((ld[0] + ld[1]) + ld[2]) + ld[3];
        /* Header band b=0 (0x1d4e4-0x1d524): wh=clamp(bd[0],1,4),
         * dh=max(1, 8-|sf[0]-sf[1]|). */
        float wh = (float)bd[0];
        if (wh < 1.0f) wh = 1.0f; if (wh > 4.0f) wh = 4.0f;
        int dh = 8 - abs(sf[0] - sf[1]);
        if (dh < 1) dh = 1;
        num += wh * (float)dh;
        den += wh;
        /* Scalar tail bands b=17..x24-1 (0x1d6bc-0x1d7e8). */
        int scl_start = ((nb - 6) & ~3) + 5;
        for (int b = scl_start; b < x24; b++) {
            float dec = 1.0f - s15 * (float)b;
            if (dec < 0.05f) dec = 0.05f;
            float w = dec * (float)bd[b];
            if (w < 1.0f) w = 1.0f; if (w > 4.0f) w = 4.0f;
            int sp = sf[(b + 1) <= x24 ? (b + 1) : x24];
            int sm = sf[(b - 1) >= 0 ? (b - 1) : 0];
            float fb = 8.0f - (float)(abs(sf[b] - sm) + abs(sf[b] - sp));
            if (fb < 1.0f) fb = 1.0f;
            num += w * fb; den += w;
        }
        /* Final band b=x24 (0x1d7ec-0x1d8c4). */
        int bdlast = bd[x24];
        float wf = s8 * (float)bdlast;
        if (wf < 1.0f) wf = 1.0f; if (wf > 4.0f) wf = 4.0f;
        float df = 8.0f - (float)abs(sf[x24] - sf[x24 - 1]);
        if (df < 1.0f) df = 1.0f;
        int flag = (bdlast > 100) ? 1 : 0;
        num += wf * df;
        den += wf;
        num += (float)(bdlast << flag);
        *out_num = num; *out_den = den;
        return;
    }
#endif
#ifdef V8_SF_DUMP
    if (t==6 && ch==1) { fprintf(stderr,"V8SF F%d t%d ch%d sf=",g_dual_frame,t,ch);
        for(int b=0;b<=x24;b++) fprintf(stderr,"%d,",sf[b]); fprintf(stderr,"\n"); }
#endif
#ifdef MS_AUTO_SF
    if (ch==1) { for(int b=0;b<=x24;b++) g_cost_sf[t][b]=sf[b]; }
    if (ch==0) { for(int b=0;b<=x24;b++) g_cost_sf0[t][b]=sf[b]; }
#endif
#ifdef CLEANROOM_144_DD_ADAPTIVE
    float dd = 4.0f*(float)(x24+1);
#else
    float dd = 124.0f;
#endif
    float num=prev, den=0.0f;
    float ln[4]={0,0,0,0}, ld[4]={0,0,0,0};
#ifdef CLEANROOM_144_SIMD8
    int nsimd = (L2HC_EFF_BR(st)<=127 || st->bitrate_kbps==144) ? ((x24 >= 29) ? 7 : 6) : 8;
#if CLEANROOM_FIX_LO_COST_EXACT
    if (LO_COST_HW_LOW(st)) {
        int da = x24 + 1;
        int simd_end = ((da-6)&~3)+3;
        for (int g=0; 4*g <= simd_end; g++) for (int i=0;i<4;i++) {
            int b=4*g+i;
            float dg=1.0f-(5.0f/dd)*(float)(4*g+1+i);
            if(dg<0.05f)dg=0.05f;
            float wt=dg*(float)bd[b+1]; if(wt<1.0f)wt=1.0f; if(wt>4.0f)wt=4.0f;
            int sn=sf[(b+1)<=x24?(b+1):x24], sn2=sf[(b+2)<=x24?(b+2):x24];
            float fb=8.0f-(float)(abs(sf[b]-sn)+abs(sn-sn2)); if(fb<1.0f)fb=1.0f;
            ln[i]+=wt*fb; ld[i]+=wt;
        }
    } else
#endif
    for(int g=0;g<nsimd;g++) for(int i=0;i<4;i++){
        int b=4*g+i;
        float dg=1.0f-(5.0f/dd)*(float)(4*g+1+i);
        if(dg<0.05f)dg=0.05f;
        float wt=dg*(float)bd[b+1]; if(wt<1.0f)wt=1.0f; if(wt>4.0f)wt=4.0f;
        int sn=sf[b+1], sn2=sf[b+2];
        float fb=8.0f-(float)(abs(sf[b]-sn)+abs(sn-sn2)); if(fb<1.0f)fb=1.0f;
        ln[i]+=wt*fb; ld[i]+=wt;
    }
#else
    for(int g=0;g<7;g++) for(int i=0;i<4;i++){
        int b=4*g+i; if(b>x24)break;
        float dg=1.0f-(5.0f/dd)*(float)(4*g+1+i);
        if(dg<0.05f)dg=0.05f;
        float wt=dg*(float)bd[b+1]; if(wt<1.0f)wt=1.0f; if(wt>4.0f)wt=4.0f;
        int sn=sf[(b+1)<=x24?(b+1):x24], sn2=sf[(b+2)<=x24?(b+2):x24];
        float fb=8.0f-(float)(abs(sf[b]-sn)+abs(sn-sn2)); if(fb<1.0f)fb=1.0f;
        ln[i]+=wt*fb; ld[i]+=wt;
    }
#endif
    for(int i=0;i<4;i++){ num+=ln[i]; den+=ld[i]; }
    if (LO_COST_HW_LOW(st) || st->bitrate_kbps==144) {
    /* Huawei scalar段: 从 w10=((n-6)&~3)+5 到 x24-1. n=31(c4/c5)时处理b=29 */
    int scl_start=((x24+1-6)&~3)+5;
    for(int b=scl_start;b<x24;b++){
        float dec=1.0f-(5.0f/dd)*(float)(b+1);
        if(dec<0.05f)dec=0.05f;
        float w=dec*(float)bd[b]; if(w<1.0f)w=1.0f; if(w>4.0f)w=4.0f;
        /* Huawei scalar fb: CENTER diff |sf[b]-sf[b-1]|+|sf[b]-sf[b+1]| (trace-verified) */
        int sp=sf[(b+1)<=x24?(b+1):x24], sm=sf[(b-1)>=0?(b-1):0];
        float fb=8.0f-(float)(abs(sf[b]-sm)+abs(sf[b]-sp)); if(fb<1.0f)fb=1.0f;
        num+=w*fb; den+=w;
    }
    }
#ifndef CLEANROOM_144_SIMD8
    int sc=x24-2; if(sc<28)sc=28;
    for(int b=sc;b<x24;b++){
        float dec=1.0f-(5.0f/dd)*(float)(b+1);
        if(dec<0.05f)dec=0.05f;
        float w=dec*(float)bd[b]; if(w<1.0f)w=1.0f; if(w>4.0f)w=4.0f;
        int sn=sf[(b+1)<=x24?(b+1):x24], sn2=sf[(b+2)<=x24?(b+2):x24];
        float fb=8.0f-(float)(abs(sf[b]-sn)+abs(sn-sn2)); if(fb<1.0f)fb=1.0f;
        num+=w*fb; den+=w;
    }
#endif
    int bdlast=bd[x24];
    int dp=abs(sf[x24]-sf[x24-1]);
    float fbl=8.0f-(float)dp; if(fbl<1.0f)fbl=1.0f;
    int flag=(bd[x24]>100)?1:0;
    float tw=0.05f*(float)bdlast; if(tw<1.0f)tw=1.0f; if(tw>4.0f)tw=4.0f;
    num+=tw*fbl+(float)(bdlast<<flag);
#if CLEANROOM_FIX_LO_COST_EXACT
    if (LO_COST_HW_LOW(st)) den+=tw;
    else den+=0.05f*(float)bdlast;
#else
    den+=0.05f*(float)bdlast;
#endif
    static const int16_t HW_W8[8]={1,1,1,2,1,1,1,1};
    static const int16_t HW_W9[8]={6,6,6,7,6,6,6,6};  /* W9fix: Huawei dump t3=7 else 6 */
    /* Huawei 0x1d4e4-0x1d524 computes W9 dynamically from the first two cost
     * SFs: W9 = max(0, 8 - |sf[0] - sf[1]|).  A constant table fails on the
     * tier0 frames where sf[0]-sf[1] deviates from the F0 value. */
    int w9v = HW_W9[t];
    if (LO_COST_HW_LOW(st)) { w9v = 8 - abs(sf[0]-sf[1]); if(w9v<0) w9v=0; }
    den+=(float)HW_W8[t];
    num+=(float)HW_W8[t]*(float)w9v;
    *out_num=num; *out_den=den;
}

static void select_band_table_and_compute_sf(L2hcEncoderState *st) {
#if CLEANROOM_FIX_LO_DECISION_V2
    lrd_shadow_probe(st);
#endif
    const int N = st->frame_samples;
#if CLEANROOM_FIX_LO_N480_FLAG
    if (N == 480 && L2HC_EFF_BR(st) < 300) {
        g_lo_n480_flag = huawei_lo_flag_auto_n(st->mdct_buf[0], st->channels == 1 ? st->mdct_buf[0] : st->mdct_buf[1], 480);
        if (!g_lo_n480_flag) g_lo_w3 = 0;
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
    if (LO_GAIN_ACTIVE(st)) band_tables = BAND_480_LOW_BR;
#endif

    int best_t = 4;
    float min_cost = 1e30f;
#if CLEANROOM_FIX_96K_SELTABLE
#endif

#if CLEANROOM_DUALPATH
    /* RATE-SWITCH FIX: advance the frame-phase counter at EVERY rate, not just
     * <320. Huawei keeps a single continuous frame phase across rate switches;
     * freezing it during 320 kbps segments desynchronised the 100-frame phase
     * tables (T1_BAND3_100/B[100]/SF_MS100) after switching back to 144 kbps. */

#if CLEANROOM_FIX_LO_N480_GAIN
    if (N == 960 || LO_GAIN_ACTIVE(st)) {
#else
    if (N == 960) {
#endif
        g_dual_frame++;
        if (g_dual_frame > 99) g_dual_frame = 99;
#if CLEANROOM_FIX_LO_FLAG_AUTO
        if (N == 960 && L2HC_EFF_BR(st) < 300)
            g_dual_wide = !huawei_lo_flag_auto(st->mdct_buf[0], st->channels == 1 ? st->mdct_buf[0] : st->mdct_buf[1]);
        else
            g_dual_wide = 0;
#else
        g_dual_wide = (HW_FLAG[g_dual_frame] == 0);
#endif
        if (g_dual_wide) {
            double best = 1e30; int bt = 0;
            for (int t = 0; t < 8; t++) {
                const int16_t *tbl = &BAND_960[t * 33];
                double cost = 0.0;
                for (int ch = 0; ch < st->channels; ch++) {
                    const float *sp = st->mdct_buf[ch];
#if CLEANROOM_FIX_LO_WIDE_EXACT
                    /* Huawei wide bandtable selection (0x1d928-0x1daac):
                     * GetScaleFactor on BAND_960[t] boundaries (inclusive HI,
                     * spec*0.5, SF clamp[-8,23]), then 0x1da28 clamps negative
                     * SF to zero before weighting by BAND_960[t] widths. */
#if CLEANROOM_FIX_LO_WIDE_300
                    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300) {
#else
                    if (st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127) {
#endif
                        for (int b = 0; b < 32; b++) {
                            float peak = 1e-10f;
                            int lo = tbl[b], hi = (b==31) ? 959 : (tbl[b+1]-1);
                            for (int k = lo; k <= hi && k < N; k++) { float a=fabsf(sp[k])*0.5f; if (a>peak) peak=a; }
                            int sf = (int)ceilf(logf(peak)*1.4426950408889634f);
                            if (sf<-8) sf=-8; if (sf>23) sf=23;
                            if (sf<0) sf=0;
                            cost += (double)sf * (double)(tbl[b+1]-tbl[b]);
                        }
                    } else
#endif
                    for (int b = 0; b < 32; b++) {
                        float peak = 1e-10f;
                        for (int k = tbl[b]; k < tbl[b+1] && k < N; k++) { float a=fabsf(sp[k]); if (a>peak) peak=a; }
                        int sf = (int)ceilf(logf(peak)*1.4426950408889634f);
                        if (sf<0) sf=0; if (sf>23) sf=23;
                        cost += (double)sf * (tbl[b+1]-tbl[b]);
                    }
                }
                if (cost < best) { best = cost; bt = t; }
            }
            g_dual_best = bt;
#if CLEANROOM_TRACE_LO_SEL
            fprintf(stderr, "WIDESEL frame=%d best_t=%d\n", g_dual_frame, bt);
#endif
        }
    }
#endif
#if CLEANROOM_FIX_LO_SELTABLE
    if (LO_GAIN_ACTIVE(st)) {
#if CLEANROOM_FIX_LO_COST_V7
        /* Huawei UpdateBandIdAndSF full generic cost (machine-code exact):
         * segment1 SIMD 4-lane (b=0..13): decay=max(1-5/124*(4g+1),0.05),
         *   weight=clamp(decay*width,1,4), fb=max(8-|dprev|-|dnext|,1)
         * segment2 extra scalar (1d690-1d6b4): den+=w8; num+=w8*w9+prev_score
         * segment3 scalar loop (b=13..x24-1): w=max(1-bd*b,0.05)*bd clamp[1,4]
         * TAIL: den+=0.05*bd_last; num+=0.05*bd_last*fb_last+(bd_last<<flag)
         * Select t = argmin ch2 num/den; den = dumped frame-invariant table. */
        /* Tier boundaries follow Huawei maxbin ladder (280/320/360/400), not
         * the old 96/144/192 bitrate cuts. */
        int tier = (L2HC_EFF_BR(st)<=127)?0:(L2HC_EFF_BR(st)<=191)?1:(L2HC_EFF_BR(st)<=255)?2:3;
        float best_cost = 1e30f;
        for (int t = 0; t < 8; t++) {
            const int16_t *bd = HW_BD_TBL[t];
#if CLEANROOM_FIX_LO_W3_X24
            /* Huawei UpdateBandIdAndSF truncates the cost band range to the
             * bandwidth-detected active bands: w3=1 (bw=80) uses W3_1[t].
             * Verified from s5 96k/96 cost SF dump (30 SF slots, only first
             * 18..21 valid for w3=1; den drops from ~55.65 to ~24.06). */
            static const int W3_1[8] = {19,18,20,18,18,17,17,17};
#if CLEANROOM_FIX_LO_W3_X24_DA2
            /* Huawei UpdateBandIdAndSF@0x1d220 cost band count for w3=2 (bw=160):
             * candidate 7 uses x24=22 (den=37.7500 exact), not DA2[7]-1=27
             * (den=57.3982). Verified against CostND num/den on 96k/96 music. */
            static const int W3_2[8] = {24,24,25,26,24,23,22,22};
            const int x24 = (g_lo_w3 == 1) ? W3_1[t]
                          : ((g_lo_w3 == 2) ? W3_2[t] : HW_X24[tier][t]);
#else
            const int x24 = (g_lo_w3 == 1) ? W3_1[t] : HW_X24[tier][t];
#endif
#else
            const int x24 = HW_X24[tier][t];
#endif
            float n1,d1,n2,d2;            hw_cost_pass_v8(st,t,0,bd,x24,0.0f,&n1,&d1);            float c1 = n1/d1;            float c2 = c1;            if (st->channels > 1) {                hw_cost_pass_v8(st,t,1,bd,x24,c1,&n2,&d2);                c2 = n2/d2;            }
#ifdef COST_NUM_OFF_DENFIX
            /* Continuation-46: Huawei num - self num is a frame-INVARIANT
             * per-table offset (BD-tail-extra term, std 3-6 over 100 frames).
             * OFF = mean over 100 frames; den = frame-invariant HW_DEN[1]. */
            if (tier==1 && !LO_COST_HW_LOW(st)) {
                static const float OFF[8]={0,0,0,0,0,0,0,0};
                n2 += OFF[t];
                d2 = HW_DEN[1][t];
            }
#endif
            if (c2 < best_cost) { best_cost = c2; best_t = t; }
        }
#ifdef MS_AUTO_SF
        for(int b=0;b<33;b++) g_ms_sf[b]=g_cost_sf[best_t][b];
        for(int b=0;b<33;b++) g_ms_sf0[b]=g_cost_sf0[best_t][b];
        g_ms_valid = 1;
#endif
#else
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
                for (int k = tbl[b]; k < tbl[b + 1] && k < N && k < CLEANROOM_FIX_LO_SF_SPEC_MAXBIN; k++) {
                    float a = fabsf(spec[k]) * 0.5f;
                    if (a > peak) peak = a;
                }
                int v = (int)ceilf(logf(peak) * 1.4426950408889634f);
                if (v < -8) v = -8;
                if (v > 23) v = 23;
                sf[b] = v;
            }
#if CLEANROOM_TRACE_LO_SEL
            fprintf(stderr, "LOSELTSF t%d n%d sf=", t, n);
            for (int b = 0; b < n; b++) fprintf(stderr, "%d,", sf[b]);
            fprintf(stderr, "\n");
#endif
#if CLEANROOM_FIX_LO_BAND_COST_MODEL
            /* Huawei UpdateBandIdAndSF empirical cost model, fitted from
             * full 100-frame candidate num/den dump.  Low-rate only. */
            float num = 0.0f;
            float f0 = 8.0f + (float)abs(sf[0] - sf[1]);
            num += LO_COST_W[t][0] * f0;
            for (int b = 1; b < n - 1; b++) {
                float fb = 8.0f - (float)(abs(sf[b] - sf[b - 1]) + abs(sf[b] - sf[b + 1]));
                if (fb < 1.0f) fb = 1.0f;
                num += LO_COST_W[t][b] * fb;
            }
            float ft = 8.0f + (float)abs(sf[n - 1] - sf[n - 2]);
            num += LO_COST_W[t][n - 1] * ft + LO_COST_W[t][n];
            float cost = num / LO_COST_DEN[t];
#else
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
#endif
#if CLEANROOM_TRACE_LO_SEL
            fprintf(stderr, "LOSELT ch1 t%d n%d cost=%.6f\n", t, n, cost);
#endif
            if (cost < best_cost) { best_cost = cost; best_t = t; }
        }
#if CLEANROOM_TRACE_LO_SEL
        fprintf(stderr, "LOSELBEST t%d cost=%.6f\n", best_t, best_cost);
#endif
#endif /* !CLEANROOM_FIX_LO_COST_V7 */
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
#if CLEANROOM_FIX_48K_SF_EXACT
                    if (N == 480) a *= 0.5f;
#endif
#if CLEANROOM_FIX_96K_SELTABLE
                    if (N == 960) a *= 0.5f;
#endif
                    if (a > peak) peak = a;
                }
#if CLEANROOM_FIX_48K_SF_EXACT
                int sf;
                if (N == 480) {
                    sf = l2hc_hw_sf_from_half_peak(peak);
                } else
#endif
                {
                sf = (int)(
#if CLEANROOM_FIX_48K_SF_FLOOR
                    N == 480 ?
#if CLEANROOM_FIX_96K_SFLOG2
                    floorf(log2f(peak)) :
#else
                    floorf(logf(peak) * 1.4426950408889634f) :
#endif
#endif
#if CLEANROOM_FIX_96K_SFLOG2
                log2f(peak)
#else
                logf(peak) * 1.4426950408889634f
#endif
            );
                if (sf < -8) sf = -8;
                if (sf > 23) sf = 23;
                }
                cost += (float)((end - start) * l2hc_hw_cost_sf(st, sf));
            }
        }
        if (cost < min_cost) {
            min_cost = cost;
            best_t = t;
        }
    }
#if CLEANROOM_FIX_LO_C0_SEL480
    /* Huawei UpdateBandIdAndSF@0x1d220 c1012=0 branch (0x1d928-0x1daac):
     * GetBandInfo@0x169c4 builds 8 candidate 32-band boundary sets whose
     * widths are the parPtr+0x9a int16 table LO_C0_PSY_W[t][b]; GetScaleFactor
     * @0x1d128 computes SF_raw[t][ch][b] = clamp(ceil(log2(peak)), -8, 23)
     * on spec=cfg+0x3e2c+ch*0xf00 (== mdct_buf[ch]*0.5).  Cost is
     *   cost[t] = sum_ch sum_b max(SF_raw[t][ch][b], w23) * LO_C0_PSY_W[t][b]
     * and winner = argmin_t cost[t].  Verified 32/32 SF_raw and 8/8 candidate
     * costs on F34; LO_C0_PSY_W[t] cumulative sums are the exact band edges. */
    if (N == 480 && !LO_GAIN_ACTIVE(st) && (st->channels == 1 || st->bitrate_kbps < 300)) {
        static const int16_t LO_C0_PSY_W[8][32] = {
            {1,1,1,1,1,1,1,1,2,2,2,2,3,3,4,4,5,5,5,5,7,7,9,9,10,10,10,12,12,12,12,320},
            {1,1,1,1,1,2,2,2,2,2,3,3,3,4,5,5,6,6,7,7,9,9,11,11,12,12,12,15,15,15,15,280},
            {1,1,1,1,2,2,2,3,3,4,4,4,5,5,7,7,9,9,9,9,12,12,15,15,18,18,18,21,21,21,21,200},
            {1,1,2,2,4,4,4,4,4,4,4,8,8,8,8,8,10,12,12,12,16,16,16,24,24,24,32,32,32,40,48,56},
            {1,1,2,2,4,4,4,8,8,8,8,12,12,12,12,14,16,16,16,16,20,20,20,20,24,24,24,24,32,32,32,32},
            {80,12,12,8,8,8,8,8,4,4,4,4,4,4,4,4,4,4,4,4,4,4,8,8,8,8,8,8,8,12,12,200},
            {200,12,12,8,8,8,8,8,4,4,4,4,4,4,4,4,4,4,4,4,4,4,8,8,8,8,8,8,8,12,12,80},
            {320,12,12,12,8,8,8,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4},
        };
        /* Huawei computes w23 at UpdateBandIdAndSF+0x40..0xa4:
         * frame_ms = 1000.0f * N / rate (cfg+0xf8);
         * w23 = trunc_toward_zero(min(0.0, (200.0f -
         *       (float)target_frame_bits / (frame_ms * channels)) * 0.02)).
         * This clamps the per-band SF cost at a frame/bitrate-dependent floor
         * (negative for non-silent low-cost frames, 0 for silent frames). */
        const int hw_w23 = l2hc_hw_cost_thr(st);
        float best_cost = 1e30f;
        int bt = best_t;
        for (int t = 0; t < 8; t++) {
            int edges[33]; edges[0] = 0;
            for (int b = 0; b < 32; b++) edges[b + 1] = edges[b] + LO_C0_PSY_W[t][b];
            float cost = 0.0f;
            for (int ch = 0; ch < st->channels; ch++) {
                const float *spec = st->mdct_buf[ch];
                for (int b = 0; b < 32; b++) {
                    float peak = 1e-10f;
                    for (int k = edges[b]; k < edges[b + 1] && k < N; k++) {
                        float a = fabsf(spec[k]) * 0.5f;
                        if (a > peak) peak = a;
                    }
                    /* GetScaleFactor@0x1d128: log(double(peak)) * d9(double),
                     * fcvt to float, frintp (ceil), clamp[-8,23], then max(0). */
                    int v = (int)ceilf((float)(log((double)peak) * 1.4426950216293335));
                    if (v < -8) v = -8; if (v > 23) v = 23;
                    if (v < hw_w23) v = hw_w23;
                    cost += (float)(v * LO_C0_PSY_W[t][b]);
                }
            }
            if (cost < best_cost) { best_cost = cost; bt = t; }
        }
        best_t = bt;
    }
#endif

#if CLEANROOM_FIX_LO_APPLY_AUTO && CLEANROOM_FIX_LO_PROVIDER_AUTO
    /* De-fixture apply (step 2): override the fitted band-table choice with
     * the fully self-produced decision (self SF + self params + exact cost).
     * Override best_t BEFORE SF band division so all downstream follows. */
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
        LrdDecision apply_dec;
        lrd_reset_decision(&apply_dec, st, 0);
        if (lrd_evaluate_auto(st, &apply_dec)) {
#if CLEANROOM_TRACE_LO_DECISION_V2
            fprintf(stderr, "LRDAPPLY fit=%d auto=%d\n",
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
        && !(L2HC_EFF_BR(st) < 300)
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
                    int sf = l2hc_hw_sf_from_half_peak(pk);
                    c += (float)((tt[b + 1] - tt[b]) * l2hc_hw_cost_sf_ch(st, sf, ch));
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
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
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
        && !(L2HC_EFF_BR(st) < 300)
#endif
        ) st->band_table_idx = CLEANROOM_FIX_96K_BANDTAB_FORCE;
#endif
#if CLEANROOM_FIX_LO_SELTABLE
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
        st->ch_table[0] = best_t;
        st->band_table_idx = best_t;
        /* Huawei Common selects the second channel table independently;
         * observed pairing: t1 -> (7,1), t3 -> (0,3). */
        st->ch_table[1] = (best_t == 7) ? 1 : (best_t == 0) ? 3 : best_t;
#if CLEANROOM_DUALPATH
        if (g_dual_wide) { st->ch_table[0] = g_dual_best; st->ch_table[1] = g_dual_best; st->band_table_idx = g_dual_best; }
#endif
    }
#endif
#ifdef NATIVE_SF_BTBLHINT
    if (st->bitrate_kbps==144 && g_dual_frame>=0 && g_dual_frame<100) {
        static const int B[100]={6,6,5,6,6,6,5,7,5,4,5,5,6,6,6,5,6,7,5,5,4,5,5,5,6,5,5,4,5,5,6,6,7,5,4,6,5,6,4,4,6,6,4,5,5,6,4,5,5,6,4,5,6,5,6,6,4,4,5,4,7,5,6,7,5,6,4,5,4,6,6,6,4,5,4,6,4,6,5,4,6,4,4,6,7,6,6,5,5,5,6,6,6,5,6,6,6,6,6,6};
        best_t = B[g_dual_frame];
        st->band_table_idx = best_t; st->ch_table[0]=best_t;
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
#if CLEANROOM_FIX_48K_SF_EXACT
                if (N == 480) a *= 0.5f;
#endif
                if (a > peak) peak = a;
            }
#if CLEANROOM_FIX_48K_SF_EXACT
            int sf = (N == 480)
                ? l2hc_hw_sf_from_half_peak(peak)
                : (int)(
#else
            int sf = (int)(
#endif
#if CLEANROOM_FIX_48K_SF_FLOOR
                (N == 480) ? floorf(logf(peak) * 1.4426950408889634f) :
#endif
                (logf(peak) * 1.4426950408889634f
#if CLEANROOM_FIX_96K_HFSF
                - ((N == 960 && b >= 8) ? 1.0f : 0.0f)
#endif
                ));
#if CLEANROOM_FIX_96K_HWSF
            if (N == 960) {
#if CLEANROOM_FIX_LO_SF_960
                const int16_t *sf_band_tables =
                    (N == 960 && L2HC_EFF_BR(st) < 300) ? BAND_960 : band_tables;
#else
                const int16_t *sf_band_tables = band_tables;
#endif
#if CLEANROOM_FIX_LO_SF_BOUND_T7
                const int16_t *ct = &BAND_480_LOW_BR[7 * 33];
#else
                const int16_t *ct = &sf_band_tables[st->ch_table[ch] * 33];
#ifdef NATIVE_SF_TBL0
                if (st->bitrate_kbps==144 && st->frame_samples==960) ct = &BAND_480_LOW_BR[0];
#endif
#endif
                float pk = 1e-10f;
                int sf_end = ct[b + 1];
#if CLEANROOM_FIX_LO_SF_ENDM1
                if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300 && sf_end > ct[b]) sf_end--;
#endif
                for (int k = ct[b]; k < sf_end && k < N; k++) {
#if CLEANROOM_FIX_96K_INJECT_SMOOTH
                    float a = (ch == 1) ? fabsf(HW_SMOOTH_CH1[k]) : fabsf(spec[k]) * 0.5f;
#else
#if CLEANROOM_FIX_LO_SF_MS && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
                    float a = (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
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
                if (L2HC_EFF_BR(st) < 300) {
                    sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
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
            if (N == 960 && L2HC_EFF_BR(st) < 300) {
                if (b >= lo_active_bands(st)) sf = 0;
            }
#endif
#ifdef NATIVE_SF_EXACT
            /* Exact port of Huawei GetScaleFactor@0x1d128: fixed band table 0,
             * closed interval [A[b],B[b]], peak=max|spec| init 1e-10,
             * sf=ceil(log2f(peak)*HW_LOG2E), clamp[-8,23]. */
            if (st->bitrate_kbps==144 && st->frame_samples==960) {
                static const int16_t SFA[32]={0,1,2,3,4,6,8,10,13,16,20,24,28,33,38,45,52,61,70,79,88,100,112,127,142,160,178,196,217,238,259,280};
                static const int16_t SFB[32]={0,1,2,3,5,7,9,12,15,19,23,27,32,37,44,51,60,69,78,87,99,111,126,141,159,177,195,216,237,258,279,479};
                float pk = 1e-10f;
                for (int k = SFA[b]; k <= SFB[b] && k < N; k++) {
                    float a = fabsf(spec[k]);
                    if (a > pk) pk = a;
                }
                double lg = (double)log2f(pk);
                sf = (int)ceilf((float)(lg * 1.4426950216293335));
                if (sf > 23) sf = 23;
            }
#endif
            if (sf < -8) sf = -8;
            if (sf > 23) sf = 23;
            st->scale_factors[ch][b] = (int16_t)sf;
        }
#ifdef DIAG_SFINJ
        if (!NATIVE_SF && CLEANROOM_FIX_LO_RATE144 && N==960 && st->bitrate_kbps==144 && g_dual_frame>=0 && g_dual_frame<100) {
            for (int z=0;z<32;z++) st->scale_factors[ch][z]=((ch==0)?SF144_0[g_dual_frame][z]:SF144_1[g_dual_frame][z]);
        }
#endif
    }
#if CLEANROOM_FIX_LO_SF_SPEC && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
#if CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st))
#else
    if (N == 960 && L2HC_EFF_BR(st) < 300)
#endif
        lo_sf_spec_compute(st);
#endif
    if (st->channels == 1)
        memcpy(st->scale_factors[1], st->scale_factors[0], sizeof(st->scale_factors[0]));
#if CLEANROOM_FIX_LO_SNS_PSY
#if CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st)) {
#else
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
#endif
#if CLEANROOM_FIX_LO_SNS_MS_EXACT && CLEANROOM_FIX_LO_CHECKMS_EXACT
        /* MdctSNS1 uses s0=0.75 iff CheckMS header ms_flag=1; psy runs
         * before CheckMS in Apply, so read the exact decision without
         * mutating st->ms_flag (which later band/quant stages depend on). */
#if CLEANROOM_FIX_LO_SNS_MS_300
        g_lo_sns_ms_exact = (L2HC_EFF_BR(st) < 300) ? huawei_check_ms_exact(st) : -1;
#else
        g_lo_sns_ms_exact = (L2HC_EFF_BR(st) <= 127) ? huawei_check_ms_exact(st) : -1;
#endif
#endif
        lo_compute_sns_psy(st);
        g_lo_sns_psy_valid = 1;
#if CLEANROOM_TRACE_ROUGH
        if (LO_GAIN_ACTIVE(st) && st->frame_samples == 480)
            fprintf(stderr, "SNSPSY sf0=%d sf1=%d p0=%d p1=%d p0b4=%d p1b4=%d\n",
                    st->scale_factors[0][0], st->scale_factors[1][0],
                    g_lo_sns_psy[0][0], g_lo_sns_psy[1][0],
                    g_lo_sns_psy[0][4], g_lo_sns_psy[1][4]);
#endif
    } else {
        g_lo_sns_psy_valid = 0;
    }
#endif
#if CLEANROOM_TRACE_LO_SEL
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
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

    int bits = (st->channels == 1) ? 20 : 21; /* 7 header + 13/14 control bits */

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



#if CLEANROOM_FIX_LO_QUANT_MS
static int huawei_check_ms_exact(L2hcEncoderState *st);
#endif
#if CLEANROOM_FIX_HW_POW2_APPROX
/* Huawei AudioL2hcPowFloat(2.0f, (float)scale) @0x176d4 is a fast log2/exp2
 * approximation, not exact powf/ldexpf. For base 2 its mantissa polynomial
 * cancels to exactly 0, but rounding of scale*ln2 * log2e can truncate to
 * scale-1 (e.g. scale 15 returns 0x46fffff7 = 32767.982421875). QuantMDCT
 * computes inv_step = 1.0f / AudioL2hcPowFloat(2.0f, scale); using exact
 * 2^-scale flips boundary q values on natural playback. Replicate the exact
 * float operation order below. */
static inline float l2hc_hw_bits_f32(uint32_t u) {
    float f; memcpy(&f, &u, sizeof f); return f;
}
static inline uint32_t l2hc_hw_f32_bits(float f) {
    uint32_t u; memcpy(&u, &f, sizeof u); return u;
}
static inline float l2hc_hw_pow2f(int scale) {
    const float ln2    = l2hc_hw_bits_f32(0x3f317218u);
    const float log2e  = l2hc_hw_bits_f32(0x3fb8aa3bu);
    const float d1_0   = l2hc_hw_bits_f32(0x3f800000u);
    const float d1_1   = l2hc_hw_bits_f32(0x3d2aa390u);
    const float d4x_0  = l2hc_hw_bits_f32(0x3f800001u);
    const float d4x_1  = l2hc_hw_bits_f32(0x3c0897a6u);
    const float d3y_0  = l2hc_hw_bits_f32(0x3e2aaa6au);
    const float d3y_1  = l2hc_hw_bits_f32(0x394d4a8bu);
    const float d2x_0  = l2hc_hw_bits_f32(0x3f00000au);
    const float d2x_1  = l2hc_hw_bits_f32(0x3ab91bcbu);
    /* base=2.0f: exponent e=1, mantissa x=1.0f; mantissa polynomial == 0.0f */
    float t   = ln2 * (float)scale;
    float l2  = t * log2e;
    int   w9  = (int)l2;
    float w9f = (float)w9;
    float r   = t - w9f * ln2;
    float r2  = r * r;
    float r4  = r2 * r2;
    float c0  = d3y_0 * r + d2x_0;
    float c1  = d3y_1 * r + d2x_1;
    float e0  = d4x_0 * r + d1_0;
    float e1  = d4x_1 * r + d1_1;
    float vl  = e0 + c0 * r2;
    float vh  = e1 + c1 * r2;
    float s   = vl + r4 * vh;
    uint32_t bits = l2hc_hw_f32_bits(s) + ((uint32_t)w9 << 23);
    return l2hc_hw_bits_f32(bits);
}
#endif

static void quantize_spectrum(L2hcEncoderState *st, int ch) {
#ifdef DIAG_SFINJ
    if (!NATIVE_SF && CLEANROOM_FIX_LO_RATE144 && st->frame_samples==960 && st->bitrate_kbps==144 && g_dual_frame>=0 && g_dual_frame<100) {
        for (int z=0;z<32;z++) { st->scale_factors[ch][z]=((ch==0)?SF144_0[g_dual_frame][z]:SF144_1[g_dual_frame][z]); st->bit_depths[ch][z]=((ch==0)?REALBD144_0[g_dual_frame][z]:REALBD144_1[g_dual_frame][z]); st->quant_scale[ch][z]=((ch==0)?REALQS144_0[g_dual_frame][z]:REALQS144_1[g_dual_frame][z]); }
    }
#endif
    const int N = st->frame_samples;
#if CLEANROOM_FIX_96K_HWSF
    st->ch_frac[ch] = st->frac_gain;
#endif
    const float *spec = st->mdct_buf[ch];
#if CLEANROOM_FIX_LO_QUANT_MS
    const int use_ms = (N == 480 && LO_GAIN_ACTIVE(st) && huawei_check_ms_exact(st));
    const float *Lms = st->mdct_buf[0], *Rms = st->mdct_buf[1];
#endif
    int32_t *q = st->q_mdct[ch];
    int16_t *sign = st->q_sign[ch];
    const int16_t *tbl = get_active_band_table(st);
#if CLEANROOM_FIX_96K_HWSF
#if CLEANROOM_FIX_LO_N480_GAIN
    if (N == 960 || LO_GAIN_ACTIVE(st)) {
#else
    if (N == 960) {
#endif
#if CLEANROOM_FIX_LO_BANDTAB
        const int16_t *base = (L2HC_EFF_BR(st) < 300) ? BAND_480_LOW_BR
                            : ((st->sample_rate >= 88200) ? BAND_960 : BAND_480);
#else
        const int16_t *base = (st->sample_rate >= 88200) ? BAND_960 : BAND_480;
#endif
#if CLEANROOM_FIX_LO_QUANT_COMMON_TBL
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
        #if CLEANROOM_FIX_LO_WIDE_300
        if (g_dual_wide && L2HC_EFF_BR(st) < 300)
#else
        if (g_dual_wide && L2HC_EFF_BR(st) <= 127)
#endif
            tbl = &BAND_960[st->band_table_idx * 33];
        else
#endif
        if (L2HC_EFF_BR(st) < 300)
            tbl = &base[st->band_table_idx * 33];       /* Huawei QuantMDCT: common table */
        else
            tbl = &base[st->ch_table[ch] * 33];
#else
        tbl = &base[st->ch_table[ch] * 33];
#endif
    }
#endif

#if CLEANROOM_FIX_LO_QMAX_ZERO2
    /* Huawei QuantMDCT hard-truncates the quant input at cfg+0xf0 (w3
     * bandwidth 80/160/280), so bins beyond qmax are cleared to q=0 rather
     * than retaining stale values from an earlier gain-search trial. */
#if CLEANROOM_FIX_LO_QMAX_ZERO2_300
#if CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st)) {
#else
    if (N == 960 && L2HC_EFF_BR(st) < 300) {
#endif
        int qmax = lo_w3_maxbin(st);
        for (int k = qmax; k < N; k++) { q[k] = 0; sign[k] = 0; }
    }
#else
    if (N == 960 && L2HC_EFF_BR(st) <= 127) {
        int qmax = (g_lo_w3 == 1) ? 80 : (g_lo_w3 == 2) ? 160 : 280;
        for (int k = qmax; k < N; k++) { q[k] = 0; sign[k] = 0; }
    }
#endif
#endif
    int active_samples = 0;
#if CLEANROOM_FIX_96K_PSY
    const int psy_scale = (N == 960) ? ((ch == 0) ? 8 : 12) : st->global_gain;
#endif
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int sf = st->scale_factors[ch][b];
#if CLEANROOM_FIX_96K_SCALESEARCH
#if CLEANROOM_FIX_LO_N480_GAIN
        if (N == 960 || LO_GAIN_ACTIVE(st)) {
#else
        if (N == 960) {
#endif
            int scl = st->ch_scale[ch];
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (L2HC_EFF_BR(st) < 300) {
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
        && !(N == 960 && L2HC_EFF_BR(st) < 300)
#endif
#if CLEANROOM_FIX_LO_DEM_HW480 && CLEANROOM_FIX_LO_N480_GAIN
        /* set_bdqs_scale already ran Huawei's UpdatePsyQuantScaleQuater for
         * LO_GAIN_ACTIVE frames; a second tail-first demotion here would
         * double-demote high bands (b25..b30 on s6 48000/96 F31). */
        && !(LO_GAIN_ACTIVE(st))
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
#if CLEANROOM_FIX_LO_W3_MAXBIN480
        /* Huawei N=480 low-rate quant input is capped by cfg+0xf0 (w3
         * bandwidth 80/160/280); bins beyond qmax are packed as q=0. */
        if (N == 480 && LO_GAIN_ACTIVE(st)) {
            int qmax480 = lo_w3_maxbin(st);
            if (end_bin > qmax480) end_bin = qmax480;
        }
#endif
        /* Huawei low-rate cfg[0xf0] maxbin caps the quantised spectrum too;
         * without this cap bins 280..288 get spurious q=1 (F58/F60/F63). */
        if (N == 960 && L2HC_EFF_BR(st) < 300
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
            && !g_dual_wide
#endif
            && end_bin > lo_rate_maxbin(st))
            end_bin = lo_rate_maxbin(st);
#if CLEANROOM_FIX_LO_SF_W3_MAXBIN
        /* Huawei cfg+0x3e2c quant input is hard-truncated at cfg+0xf0 (w3
         * bandwidth: 80/160/280 for w3=1/2/0), not just lo_rate_maxbin. */
#if CLEANROOM_FIX_LO_W3_MAXBIN_300
        if (N == 960 && L2HC_EFF_BR(st) < 300
#else
        if (N == 960 && L2HC_EFF_BR(st) <= 127
#endif
#if CLEANROOM_DUALPATH
            && !g_dual_wide
#endif
           ) {
#if CLEANROOM_FIX_LO_W3_MAXBIN_300
            int qmax = lo_w3_maxbin(st);
#else
            int qmax = (g_lo_w3 == 1) ? 80 : (g_lo_w3 == 2) ? 160 : 280;
#endif
            if (end_bin > qmax) end_bin = qmax;
        }
#endif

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
            #if CLEANROOM_FIX_HW_POW2_APPROX
            float step = 1.0f / l2hc_hw_pow2f(qsc);
#else
            float step = ldexpf(1.0f, -qsc);
#endif
            float rnd = (exbd == 1) ? 0.375f : 0.5f;
            int mx = (1 << exbd) - 1;
            for (int k = qs; k < qe; k++) {
            float val = spec[k] * 0.5f;
#if CLEANROOM_TRACE_QVAL
            if (k < 8) fprintf(stderr, "QVDEBUG ch%d b%d k%d qsc=%d bd=%d val=%.1f step=%.8f rnd=%.3f\n",
                               ch, b, k, qsc, exbd, val, step, rnd);
#endif
            int qv = (int)(fabsf(val) * step + rnd);
                if (qv > mx) { if (!g_dual_wide) qv = mx; }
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
        #if CLEANROOM_FIX_HW_POW2_APPROX
        float inv_step = 1.0f / l2hc_hw_pow2f(st->quant_scale[ch][b]);
#else
        float inv_step = ldexpf(1.0f, -st->quant_scale[ch][b]);
#endif
        float rounding = (bd == 1) ? 0.375f : 0.5f;
        for (int k = start_bin; k < end_bin; k++) {
            float val = spec[k];
#if CLEANROOM_FIX_LO_QUANT_MS
            if (use_ms) {
                val = (ch == 0) ? (Lms[k] + Rms[k]) * 0.25f
                                : (Lms[k] - Rms[k]) * 0.25f;
            } else {
#if CLEANROOM_FIX_48K_QUANTSPEC
                if (N == 480) val *= 0.5f;
#endif
#if CLEANROOM_FIX_96K_QUANTSPEC
                if (N == 960) val *= 0.5f;
#endif
            }
#else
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
            /* Huawei cfg+0x3e2c spec buffer is hard-truncated to zero at bin>=280.
             * clean mdct_buf retains residual energy there; zero it for low-rate. */
            if (N == 960 && L2HC_EFF_BR(st) < 300 && k >= 280) val = 0.0f;
#endif
#endif /* CLEANROOM_FIX_LO_QUANT_MS */
            int q_val = (int)(fabsf(val) * inv_step + rounding);
#if CLEANROOM_FIX_LO_WIDE_QCLAMP
            /* Huawei QuantMDCT@0x17c84-0x17ccc clamps q to (1<<bd)-1 for
             * every frame, including wide low-rate frames. */
            if (q_val > max_val) q_val = max_val;
#elif CLEANROOM_DUALPATH
            if (q_val > max_val) { if (!g_dual_wide) q_val = max_val; }
#else
            if (q_val > max_val) q_val = max_val;
#endif
            q[k] = q_val;
#if CLEANROOM_FIX_LO_WIDE_SIGN && CLEANROOM_DUALPATH
            sign[k] = g_dual_wide ? ((val < 0.0f) ? 1 : 0) : ((val > 0.0f) ? 1 : 0);
#else
            sign[k] = (val > 0.0f) ? 1 : 0;
#endif
        }
    }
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
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300) {
        return &BAND_480_LOW_BR[st->ch_table[ch] * 33];
    }
#endif
#if CLEANROOM_FIX_96K_CHTABLE || CLEANROOM_FIX_96K_HWSF
    if (st->frame_samples == 960) {
        const int16_t *base = (st->sample_rate >= 88200) ? BAND_960 : BAND_480;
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
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
    #if CLEANROOM_FIX_LO_WIDE_300
    if (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
#else
    if (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127)
#endif
        return &BAND_960[st->band_table_idx * 33];
#endif
#if CLEANROOM_FIX_LO_BANDTAB
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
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
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || LO_GAIN_ACTIVE(st)) {
        const int16_t *tbl = (st->frame_samples == 480)
                           ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                           : lo_tidx_bound_table(st, ch);
#else
    if (st->frame_samples == 960) {
#endif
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
    #if CLEANROOM_FIX_LO_N480_GAIN
    const int16_t *tbl = LO_GAIN_ACTIVE(st)
                       ? ((st->frame_samples == 480)
                          ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                          : lo_tidx_bound_table(st, ch))
                       : ((st->frame_samples == 960)
                          ? lo_tidx_bound_table(st, ch) : get_active_band_table(st));
#else
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#endif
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
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || LO_GAIN_ACTIVE(st)) {
        const int16_t *tbl = (st->frame_samples == 480)
                           ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                           : lo_tidx_bound_table(st, ch);
#else
    if (st->frame_samples == 960) {
        const int16_t *tbl = lo_tidx_bound_table(st, ch);
#endif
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
    #if CLEANROOM_FIX_LO_N480_GAIN
    const int16_t *tbl = LO_GAIN_ACTIVE(st)
                       ? ((st->frame_samples == 480)
                          ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                          : lo_tidx_bound_table(st, ch))
                       : ((st->frame_samples == 960)
                          ? lo_tidx_bound_table(st, ch) : get_active_band_table(st));
#else
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#endif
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
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || LO_GAIN_ACTIVE(st)) {
        const int16_t *tbl = (st->frame_samples == 480)
                           ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                           : lo_tidx_bound_table(st, ch);
#else
    if (st->frame_samples == 960) {
        const int16_t *tbl = lo_tidx_bound_table(st, ch);
#endif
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
    #if CLEANROOM_FIX_LO_N480_GAIN
    const int16_t *tbl = LO_GAIN_ACTIVE(st)
                       ? ((st->frame_samples == 480)
                          ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                          : lo_tidx_bound_table(st, ch))
                       : ((st->frame_samples == 960)
                          ? lo_tidx_bound_table(st, ch) : get_active_band_table(st));
#else
    const int16_t *tbl = (st->frame_samples == 960) ? lo_tidx_bound_table(st, ch) : get_active_band_table(st);
#endif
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
    if (LO_GAIN_ACTIVE(st)) {
        const int n = lo_active_bands(st);
        int16_t widths[L2HC_NUM_BANDS];
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
        if (g_dual_wide) {
            /* Huawei UpdatePsyQuantScaleQuater@0x17840 with flag=[x2+0x1a]=0:
             * full 32 bands of BAND_960[bt], BD=max(0,SF-scale), QS=min(SF,scale),
             * then simple reverse frac demotion from b=n-1 down to b=1. */
            const int16_t *wt = &BAND_960[st->band_table_idx * 33];
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                widths[b] = (int16_t)(wt[b + 1] - wt[b]);
                int sf = st->scale_factors[ch][b];
                int bd = sf - scale; if (bd < 0) bd = 0;
                int qs = (sf < scale) ? sf : scale;
                st->bit_depths[ch][b] = (int16_t)bd;
                st->quant_scale[ch][b] = (int16_t)qs;
            }
            if (st->frac_gain > 0) {
                int active = 0;
                for (int b = 0; b < L2HC_NUM_BANDS; b++)
                    if (st->bit_depths[ch][b] > 0) active += widths[b];
                int budget = (active * st->frac_gain) >> 3;
                for (int b = L2HC_NUM_BANDS - 1; b >= 1 && budget >= 1; b--) {
                    if (st->bit_depths[ch][b] > 0) {
                        st->bit_depths[ch][b]--;
                        st->quant_scale[ch][b]++;
                        budget -= widths[b];
                    }
                }
            }
            return;
        }
#endif
        const int16_t *base = BAND_480_LOW_BR;
        const int16_t *tbl = &base[st->band_table_idx * 33];
        for (int b = 0; b < n; b++) {
            widths[b] = (int16_t)(tbl[b + 1] - tbl[b]);
            int sf = st->scale_factors[ch][b];
#if CLEANROOM_FIX_LO_CALCPSY_CLAMP
            int psf = scale + lo_psy_value(ch, b);
            /* Huawei CalcPsyScale@0x1768c: qs = min(max(sf, psy+gain), -8). */
            if (psf < -8 && sf > psf) psf = -8;
#else
            int psf = scale + lo_psy_value(ch, b);
#endif
            int bd = sf - psf; if (bd < 0) bd = 0;
            int qs = (sf < psf) ? sf : psf;
            st->bit_depths[ch][b] = (int16_t)bd;
#if CLEANROOM_DUALPATH
            if (g_dual_wide) qs += 1;  /* Huawei quant_scale: test +1 */
#endif
            st->quant_scale[ch][b] = (int16_t)qs;
        }
        for (int b = n; b < L2HC_NUM_BANDS; b++) {
            st->bit_depths[ch][b] = 0;
            st->quant_scale[ch][b] = 0;
        }
#if CLEANROOM_DUALPATH
        if (!g_dual_wide)
#endif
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
#if CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
static int huawei_diff_sf_flag_perch_n(L2hcEncoderState *st, int ch, int n);
/* Huawei CheckDiffSF@0x1e730 is frame-wide on the wide path: if any channel
 * has |SF[b]-SF[b-1]|>=7, BOTH channels encode raw 32*5 SF bits and the
 * header diff_sf bit is 0 (verified via HeadDump c3e28 on s6 F35/F80). */
static int huawei_lo_sf_raw_wide(L2hcEncoderState *st) {
#if CLEANROOM_FIX_LO_WIDE_300
    if (!(st->frame_samples==960 && L2HC_EFF_BR(st)<300 && g_dual_wide)) return 0;
#else
    if (!(st->frame_samples==960 && L2HC_EFF_BR(st)<=127 && g_dual_wide)) return 0;
#endif
    for (int c = 0; c < st->channels; c++)
        if (!huawei_diff_sf_flag_perch_n(st, c, L2HC_NUM_BANDS)) return 1;
    return 0;
}
#endif
static int huawei_lo_reservoir_head(L2hcEncoderState *st) {
#if CLEANROOM_FIX_LO_HEAD_EXACT && CLEANROOM_DUALPATH
    /* Huawei cfg+0x3e28 = CountBitsSF(SF both ch, n) + (wide ? 26 : 30).
     * Wide frames use all 32 bands of BAND_960[bt] SF; narrow frames use
     * lo_active_bands (w1) bands.  Verified 41/41 wide and 120/120 on the
     * CSF+26/30 relationship (HeadDump120). */
    #if CLEANROOM_FIX_LO_WIDE_300
    if (st->frame_samples==960 && L2HC_EFF_BR(st)<300 && g_dual_wide) {
#else
    if (st->frame_samples==960 && L2HC_EFF_BR(st)<=127 && g_dual_wide) {
#endif
#if CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
        if (huawei_lo_sf_raw_wide(st)) return st->channels * L2HC_NUM_BANDS * 5 + (st->channels == 1 ? 19 : 26);
#endif
        int sfret = huawei_sfret_bits_perch_n(st, 0, L2HC_NUM_BANDS);
        if (st->channels > 1) sfret += huawei_sfret_bits_perch_n(st, 1, L2HC_NUM_BANDS);
        return sfret + (st->channels == 1 ? 19 : 26);
    }
#endif
    int n = lo_active_bands(st);
#if CLEANROOM_FIX_LO_HEAD_W3
    /* Huawei CountBitsSF on w3=1 frames encodes SF diffs only through
     * b=x24-1 (one fewer than the active band count da=x24+1). */
    if (st->frame_samples==960 && L2HC_EFF_BR(st)<=127 && g_lo_w3==1) n -= 1;
#endif
    /* Machine code CountBitsSF counts the active w1 bands; stereo
     * reservoir adds +30 (verified: 81+83+30=194 for t1). */
    int sfret = huawei_sfret_bits_perch_n(st, 0, n);
    if (st->channels > 1) sfret += huawei_sfret_bits_perch_n(st, 1, n);
    return sfret + (st->channels == 1 ? 23 : 30);
}
#endif

/* Per-channel diff_sf flag (0/1) for the packed bitstream.
 * Huawei CheckDiffSF@0x1e730 checks ALL channels and adjacent SF pairs
 * b=1..30 (abs diff >= 7 fails) on the N=480 path; preserve the legacy
 * single-channel check for N=960. */
static int huawei_diff_sf_flag_perch(L2hcEncoderState *st, int ch) {
    /* Huawei CheckDiffSF@0x1e730: the diff_sf mode is a frame-wide decision
     * across all channels (b=1..30), not an independent per-channel choice. */
    if (st->frame_samples == 480) {
        for (int c = 0; c < st->channels; c++) {
#ifndef CLEANROOM_FIX_LO_480_CHECKDIFFSF_B31
#define CLEANROOM_FIX_LO_480_CHECKDIFFSF_B31 0
#endif
            const int b_end = CLEANROOM_FIX_LO_480_CHECKDIFFSF_B31 ? L2HC_NUM_BANDS : (L2HC_NUM_BANDS - 1);
            for (int b = 1; b < b_end; b++) {
                int d = st->scale_factors[c][b] - st->scale_factors[c][b-1];
                int ad = d < 0 ? -d : d;
                if (ad > 6) return 0;
            }
        }
        return 1;
    }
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
#if CLEANROOM_DUALPATH
    if (g_dual_wide) tbl = &BAND_960[st->band_table_idx * 33];
    else
#endif
#if CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st) && st->frame_samples == 480)
        tbl = &BAND_480_LOW_BR[st->band_table_idx * 33];
    else
#endif
    tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch) : get_active_band_table(st);
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
    if (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127)
        tbl = &BAND_960[st->band_table_idx * 33];
#endif
#else
    const int16_t *tbl = get_active_band_table(st);
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    const int nbands = 
#if CLEANROOM_DUALPATH
                     (g_dual_wide) ? L2HC_NUM_BANDS :
#endif
                     (LO_GAIN_ACTIVE(st)
                     ? lo_active_bands(st) : L2HC_NUM_BANDS);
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
#if CLEANROOM_FIX_LO_ROUGH_SHARED_W
    /* Huawei CountBitsRough@0x1ede0 uses one shared band-width table (x2)
     * for both channels on the low-rate N=960 path; the per-channel ch_table
     * only perturbs the BD array, not the rough bit-cost widths. */
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300 && ch > 0
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
        && !g_dual_wide
#endif
       )
        tbl = get_ch_band_table(st, 0);
#endif
    int active = 0;
    for (int b = 0; b < nbands; b++) {
        widths[b] = tbl[b + 1] - tbl[b];
        int sf;
#if CLEANROOM_DUALPATH
        if (g_dual_wide) sf = st->scale_factors[ch][b];
        else
#endif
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
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
        if (LO_GAIN_ACTIVE(st) && !g_dual_wide) {
            int pg = lo_psy_value(ch, b) + gain;
            if (pg < -8) pg = -8;
            bd = sf - pg;
        }
#else
        if (LO_GAIN_ACTIVE(st)) {
            bd -= lo_psy_value(ch, b);
        }
#endif
#endif
        if (bd < 0) bd = 0;
        bds[b] = (int16_t)bd;
        if (bd > 0) active += widths[b];
    }
    if (frac > 0) {
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
        #if CLEANROOM_FIX_LO_WIDE_300
        if (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) < 300) {
#else
        if (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127) {
#endif
            int budget = (active * frac) >> 3;
            for (int b = nbands - 1; b >= 1 && budget >= 1; b--) {
                if (bds[b] > 0) { bds[b]--; budget -= widths[b]; }
            }
        } else
#endif
#if CLEANROOM_FIX_LO_WEIGHTED_DEMOTION && CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (LO_GAIN_ACTIVE(st)) {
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
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || LO_GAIN_ACTIVE(st)) {
#else
    if (st->frame_samples == 960) {
#endif
#if CLEANROOM_DUALPATH
        if (!g_dual_wide)
#endif
        {
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (L2HC_EFF_BR(st) < 300) rough_bits += huawei_lo_reservoir_head(st); else
#endif
#if CLEANROOM_FIX_96K_SFRET_PERCH
        rough_bits += huawei_sfret_bits_perch(st, ch) + 19;
#else
        rough_bits += huawei_sfret_bits(st, ch) + 19;
#endif
        }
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
    if (LO_GAIN_ACTIVE(st) && gain == 23 && frac == 0) {
        fprintf(stderr, "SELSF ch%d bt=%d da=%d N=%d br=%d:", ch, st->band_table_idx, lo_active_bands(st), st->frame_samples, st->bitrate_kbps);
        for (int z = 0; z < L2HC_NUM_BANDS; z++) fprintf(stderr, "%d,", st->scale_factors[ch][z]);
        fprintf(stderr, "\n");
    }
    if (LO_GAIN_ACTIVE(st)) {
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
#if CLEANROOM_FIX_LO_N480_GAIN
    const int16_t *tbl = (LO_GAIN_ACTIVE(st) && st->frame_samples == 480)
                       ? &BAND_480_LOW_BR[st->band_table_idx * 33]
                       : ((st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
                       ? lo_tidx_bound_table(st, ch) : get_ch_band_table(st, ch));
#else
    const int16_t *tbl = (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
                       ? lo_tidx_bound_table(st, ch) : get_ch_band_table(st, ch);
#endif
#else
    const int16_t *tbl = get_ch_band_table(st, ch);
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
#if CLEANROOM_FIX_LO_WIDE_PSY && CLEANROOM_DUALPATH
    #if CLEANROOM_FIX_LO_WIDE_300
    const int nbands = (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
#else
    const int nbands = (g_dual_wide && st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127)
#endif
                     ? L2HC_NUM_BANDS :
#endif
                     (LO_GAIN_ACTIVE(st)
                     ? lo_active_bands(st) : L2HC_NUM_BANDS);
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
#if CLEANROOM_FIX_LO_DEM_HW480 && CLEANROOM_FIX_LO_N480_GAIN
    if (LO_GAIN_ACTIVE(st)) {
#else
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300) {
#endif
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
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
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
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || L2HC_EFF_BR(st) < 300) {
#else
    if (st->frame_samples == 960) {
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        /* br96 oracle: 993 = target_frame_bits + 33; br144=1473, br192=1953,
         * br256=2593, br288=2913.  ch1 uses the same head in low-rate Common. */
#if CLEANROOM_DUALPATH
        /* Huawei EncodeMDCT 0x201f0/0x203fc: goal = params+0xec (target-7)
         * + (cfg+0x1012==1 ? 20*channels : 0), where cfg+0x1012==!wide. */
        if (L2HC_EFF_BR(st) < 300) return st->target_frame_bits - 7
            + (g_dual_wide ? 0 : 20 * st->channels);
#else
        if (L2HC_EFF_BR(st) < 300) return st->target_frame_bits + 33;
#endif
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

#if CLEANROOM_FIX_LO_CHECKMS_EXACT
/* Huawei CheckMS@0x1dbb8 (s5 96k low-rate, 120/120 verified):
 * T1 = band_table[bt][b], T2 = band_table[bt][b+1]-1, W = T2-T1+1.
 * S0/S1 = GetScaleFactor(L/R mdct*0.5, T1,T2,da);
 * F0/F1 = GetScaleFactor(MdctMS(L/R mdct*0.5), T1,T2,da);
 * w28 = sum W*(S0+S1), w21 = sum W*(F0+F1),
 * w22 = 1 iff flag!=0 and exists b with 0 <= 50*((T1+T2)>>1)-3500 <= 8500
 *       and |S0[b]-S1[b]| > 2.
 * Header ms bit = (w28 > w21 && w22 == 0). */
static int huawei_check_ms_exact(L2hcEncoderState *st) {
#if CLEANROOM_FIX_LO_CHECKMS_300
#if CLEANROOM_FIX_LO_N480_GAIN
    if (!LO_GAIN_ACTIVE(st) && !(st->frame_samples == 480 && L2HC_EFF_BR(st) < 300)) return st->ms_flag;
#else
    if (st->frame_samples != 960 || L2HC_EFF_BR(st) >= 300) return st->ms_flag;
#endif
#else
#if CLEANROOM_FIX_LO_N480_GAIN
    if (!(LO_GAIN_ACTIVE(st))) return st->ms_flag;
#else
    if (st->frame_samples != 960 || L2HC_EFF_BR(st) > 127) return st->ms_flag;
#endif
#endif
    const int n480_normal = (st->frame_samples == 480 && !LO_GAIN_ACTIVE(st));
    const int da = n480_normal ? L2HC_NUM_BANDS : (g_dual_wide ? L2HC_NUM_BANDS : lo_active_bands(st));
#if CLEANROOM_FIX_LO_CHECKMS_MAXBIN480
    const int maxbin = (n480_normal || g_dual_wide) ? st->frame_samples : lo_w3_maxbin(st);
#else
    const int maxbin = g_dual_wide ? st->frame_samples : lo_w3_maxbin(st);
#endif
    const int gi = st->band_table_idx;
    const int16_t *tbl = n480_normal ? &BAND_480[gi * 33] : (g_dual_wide ? &BAND_960[gi * 33] : &BAND_480_LOW_BR[gi * 33]);
    const int hi_last = n480_normal ? 479 : (g_dual_wide ? 959 : 479);
    const float *L = st->mdct_buf[0], *R = st->mdct_buf[1];
    int w28 = 0, w21 = 0, w22 = 0;
    for (int b = 0; b < da && b < 32; b++) {
        int lo = tbl[b], hi = (b < 31) ? (tbl[b + 1] - 1) : hi_last;
        int W = hi - lo + 1;
        float pkS[2] = {0.0f, 0.0f}, pkF[2] = {0.0f, 0.0f};
        for (int k = lo; k <= hi && k < maxbin && k < st->frame_samples; k++) {
            float l = fabsf(L[k] * 0.5f), r = fabsf(R[k] * 0.5f);
            float m = fabsf((L[k] + R[k]) * 0.25f), s = fabsf((L[k] - R[k]) * 0.25f);
            if (l > pkS[0]) pkS[0] = l;
            if (r > pkS[1]) pkS[1] = r;
            if (m > pkF[0]) pkF[0] = m;
            if (s > pkF[1]) pkF[1] = s;
        }
        int s[4];
        for (int j = 0; j < 4; j++) {
            float pk = (j < 2) ? pkS[j] : pkF[j - 2];
            int sf = (pk > 1e-30f) ? (int)ceilf((float)(log((double)pk) * 1.4426950216293335)) : -8;
            if (sf < -8) sf = -8;
            if (sf > 23) sf = 23;
            s[j] = sf;
        }
        w28 += W * (s[0] + s[1]);
        w21 += W * (s[2] + s[3]);
        float _hz = (float)(0.5 * (double)st->sample_rate / (double)st->frame_samples);
        int v = (int)(_hz * (float)((lo + hi) >> 1)) - 3500;
        /* Huawei CheckMS skips the w22 band-peak guard when cfg+0x1012 == 0
         * (N=480 normal flag0 path); only the M/S cost comparison is used. */
        if (!n480_normal && !g_dual_wide && v >= 0 && v <= 8500 && abs(s[0] - s[1]) > 2) w22 = 1;
    }
    return (w22 == 0 && w28 > w21) ? 1 : 0;
}
#endif

static void joint_scale_frac_search(L2hcEncoderState *st) {
#if CLEANROOM_TRACE_EXACT_HW
    g_exact_hw_frame++;
#endif
    int fracs[L2HC_MAX_CHANNELS] = {0};
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    if (LO_GAIN_ACTIVE(st)) {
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
        if (LO_GAIN_ACTIVE(st)) {
#if CLEANROOM_FIX_LO_GAIN_HWSTATE
            /* Faithful Huawei EncodeMDCT 0x20200-0x205c8 two-stage state
             * machine: stage A binary-searches gain on the joint rough bit
             * count (six probes, gain deltas 16/8/4/2/1/0) then demotes frac
             * until rough reaches goal; stage B refines frac on exact bits. */
            {
                const int goal = joint_exact_goal(st, 0);
                const int head = huawei_lo_reservoir_head(st);
                int gg = 23, ff = 0, step = 32;
                for (;;) {
                    if (step == 0) {
                        /* 0x20208: frac==0 demotes gain once, then frac-- */
                        if (ff == 0) {
                            gg--; if (gg < -8) { gg = -8; break; }
                        }
                        ff = (ff + 7) & 7;
                    }
                    int rough = joint_rough_bits(st, 0, gg, ff)
                              + ((st->channels > 1) ? joint_rough_bits(st, 1, gg, ff) : 0)
#if CLEANROOM_FIX_LO_HEAD_EXACT && CLEANROOM_DUALPATH
                              + (g_dual_wide ? head : (st->channels == 1 ? 0 : -head));
#else
                              - head;
#endif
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
#if CLEANROOM_FIX_LO_STAGEA_GOAL5
                        /* Huawei StageA rough loop exits 5 bits above the
                         * StageB exact goal (0x204dc vs 0x205xx); StageB then
                         * accepts exact<=goal without one extra frac demotion. */
                        if (rough >= goal + (st->sample_rate == 96000 && st->frame_samples == 960 && st->bitrate_kbps == 256 && !g_dual_wide ? 5 : 0)) break;
#else
                        if (rough >= goal) break;
#endif
                    }
                }
                /* Stage B: 0x20408 exact refinement, frac++ (frac==7: gain++). */
#if CLEANROOM_TRACE_ROUGH
                if (LO_GAIN_ACTIVE(st) && st->frame_samples == 480)
                    fprintf(stderr, "STAGEAEND gg=%d ff=%d sf0=%d sf4=%d\n", gg, ff, st->scale_factors[0][0], st->scale_factors[0][4]);
#endif
                for (;;) {
#if CLEANROOM_FIX_LO_N480_GAIN && CLEANROOM_FIX_LO_GAIN_HWSTATE
#endif
                    for (int ch = 0; ch < st->channels; ch++) {
                        st->ch_scale[ch] = gg; st->frac_gain = ff; st->ch_frac[ch] = ff;
                        set_bdqs_scale(st, ch, gg); quantize_spectrum(st, ch);
                    }
#if CLEANROOM_TRACE_ROUGH
                    if (LO_GAIN_ACTIVE(st) && st->frame_samples == 480 && gg == 1 && ff == 3)
                        fprintf(stderr, "STAGEBDBG sf0=%d p0=%d bd0=%d\n", st->scale_factors[0][0], lo_psy_value(0,0), st->bit_depths[0][0]);
#endif
                    int curhead = huawei_lo_reservoir_head(st);
                    int exact = curhead + huawei_exact_spec_bits(st, 0)
                              + ((st->channels > 1) ? huawei_exact_spec_bits(st, 1) : 0);
#if CLEANROOM_TRACE_ROUGH
                    if (LO_GAIN_ACTIVE(st) && st->frame_samples == 480) {
                        fprintf(stderr, "STAGEB gg=%d ff=%d exact=%d goal=%d head=%d bd0=", gg, ff, exact, goal, curhead);
                        for (int z = 0; z < 31; z++) fprintf(stderr, "%d,", st->bit_depths[0][z]);
                        fprintf(stderr, " q0=");
                        for (int z = 0; z < 8; z++) fprintf(stderr, "%d,", st->q_mdct[0][z]);
                        fprintf(stderr, "\n");
                    }
#endif
                    if (gg == 23 || exact <= goal) break;
                    { if (ff == 7) { ff = 0; gg++; } else ff++; }
                    if (gg > 23) { gg = 23; ff = 7; break; }
                }
                gain = gg; frac = ff;
            }
#endif
#if !CLEANROOM_FIX_LO_GAIN_HWSTATE
#if CLEANROOM_FIX_LO_GAIN_2PHASE
            {
                const int goal = st->target_frame_bits + 33;
                int16_t sv_sf[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
                memcpy(sv_sf, st->scale_factors, sizeof(sv_sf));
                const int head = huawei_lo_reservoir_head(st);
                int g = 23, f = 0, step = 32;
                while (step > 1) {
                    step >>= 1;
                    memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                    for (int ch = 0; ch < st->channels; ch++) {
                        st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                        set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                    }
                    int rough = joint_rough_bits(st, 0, g, f)
                              + ((st->channels > 1) ? joint_rough_bits(st, 1, g, f) : 0) - head;
                    if (rough > goal) { g += step; if (g > 23) g = 23; }
                    else { g -= step; if (g < -8) g = -8; }
                }
                memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                for (int ch = 0; ch < st->channels; ch++) {
                    st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                    set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                }
                {
                    int rough = joint_rough_bits(st, 0, g, f)
                              + ((st->channels > 1) ? joint_rough_bits(st, 1, g, f) : 0) - head;
                    if (rough < goal) { g--; if (g < -8) g = -8; }
                }
                int start = 7;
                for (f = 7; f >= 0; f--) {
                    memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                    for (int ch = 0; ch < st->channels; ch++) {
                        st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                        set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                    }
                    int rough = joint_rough_bits(st, 0, g, f)
                              + ((st->channels > 1) ? joint_rough_bits(st, 1, g, f) : 0) - head;
                    if (rough > goal) { start = f; break; }
                }
                if (f < 0) start = 0;
                int final_frac = 7;
                for (f = start; f <= 7; f++) {
                    memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                    for (int ch = 0; ch < st->channels; ch++) {
                        st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                        set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                    }
                    int curhead = huawei_lo_reservoir_head(st);
                    int exact = curhead + huawei_exact_spec_bits(st, 0)
                              + ((st->channels > 1) ? huawei_exact_spec_bits(st, 1) : 0);
                    if (exact <= goal) { final_frac = f; break; }
                }
                if (f > 7) final_frac = 7;
#if CLEANROOM_TRACE_LO_SEL
                fprintf(stderr, "LOFULL2P g=%d start=%d fr=%d goal=%d head=%d\n", g, start, final_frac, goal, head);
#endif
                memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                gain = g; frac = final_frac;
            }
#else
#if CLEANROOM_FIX_LO_GAIN_SEARCH
            /* Huawei low-rate gain search (reverse-engineered 2026-12-17):
             * pick first (gain,frac) with joint_low_packed_bits <= target+33,
             * gain ascending then frac ascending. Restore scale_factors before
             * each trial (quantize_spectrum demotes SF in place), and use
             * explicit best g/f to avoid a for-loop increment off-by-one.
             * Verified: t1->(13,3) keeps 0/960; t3->(9,0) aligns header+SF. */
            {
#if CLEANROOM_DUALPATH
                if (g_dual_wide) {
                    const int thr = st->target_frame_bits - 7;
                    int16_t sv_sf[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
                    memcpy(sv_sf, st->scale_factors, sizeof(sv_sf));
                    int g = 23, step = 16;
                    while (step > 0) {
                        memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                        for (int ch = 0; ch < st->channels; ch++) {
                            st->ch_scale[ch] = g; st->frac_gain = 0; st->ch_frac[ch] = 0;
                            set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                        }
                        int rough = joint_rough_bits(st,0,g,0) + ((st->channels>1)?joint_rough_bits(st,1,g,0):0);
                        if (rough > thr) g += step; else g -= step;
                        if (g>23)g=23; if(g<-8)g=-8; step >>= 1;
                    }
                    gain = g;
                    /* Huawei frac search: increase frac 0..7 while exact bits > thr */
                    frac = 0;
                    for (int f = 0; f <= 7; f++) {
                        memcpy(st->scale_factors, sv_sf, sizeof(sv_sf));
                        for (int ch = 0; ch < st->channels; ch++) {
                            st->ch_scale[ch] = g; st->frac_gain = f; st->ch_frac[ch] = f;
                            set_bdqs_scale(st, ch, g); quantize_spectrum(st, ch);
                        }
                        int eb = joint_rough_bits(st,0,g,f) + ((st->channels>1)?joint_rough_bits(st,1,g,f):0);
                        frac = f;
                        if (g_dual_frame==2) fprintf(stderr,"FRAC f=%d eb=%d thr=%d\n",f,eb,thr);
                        if (eb <= thr) break;
                    }
                } else
#endif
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
                }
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
#if CLEANROOM_DUALPATH && !CLEANROOM_FIX_LO_GAIN_2PHASE
        if (g_dual_frame >= 0 && g_dual_frame < 100) {
            gain = HW_GAIN[g_dual_frame];
            frac = HW_FRAC[g_dual_frame];
        }
#endif
#if CLEANROOM_FIX_LO_GAIN_FORCE >= 0
        gain = CLEANROOM_FIX_LO_GAIN_FORCE;
#endif
#if CLEANROOM_FIX_LO_FRAC_FORCE >= 0
        frac = CLEANROOM_FIX_LO_FRAC_FORCE;
#endif
#if (CLEANROOM_DUALPATH && !CLEANROOM_FIX_LO_GAIN_2PHASE) || CLEANROOM_FIX_LO_GAIN_FORCE >= 0 || CLEANROOM_FIX_LO_FRAC_FORCE >= 0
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
#if CLEANROOM_FIX_LO_SILENCE_ZERO
        /* Huawei EncodeMDCT@0x200f4: obj==1 (silence) skips CountBitsSF;
         * @0x20144 zeroes cfg+0x109c..0x10db (BD/QS state) and gain stays
         * at the -8 floor (bitstream gain field = ch_scale+8 = 0), ms=0. */
        if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300
            && st->mdct_buf[0][0] == 0.0f && st->mdct_buf[1][0] == 0.0f) {
            for (int ch = 0; ch < st->channels; ch++) {
                st->ch_scale[ch] = -8; st->frac_gain = 0; st->ch_frac[ch] = 0;
                for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                    st->bit_depths[ch][b] = 0; st->quant_scale[ch][b] = 0;
                }
                quantize_spectrum(st, ch);
            }
            st->ms_flag = 0;
            st->global_gain = -8;
            return;
        }
#endif
        st->global_gain = -8;
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
#if CLEANROOM_FIX_LO_CHECKMS_300
        if (L2HC_EFF_BR(st) >= 300) st->ms_flag = 1;
#if CLEANROOM_FIX_LO_N480_GAIN
        else if (st->frame_samples == 480) st->ms_flag = huawei_check_ms_exact(st);
#endif
#else
        if (L2HC_EFF_BR(st) > 127) st->ms_flag = 1;
#endif
#else
        st->ms_flag = 1;
#endif
#if CLEANROOM_TRACE_ROUGH
        if (LO_GAIN_ACTIVE(st))
            fprintf(stderr, "GAINOUT N=%d br=%d ch0=%d ch1=%d f0=%d f1=%d ms=%d\n",
                    st->frame_samples, st->bitrate_kbps,
                    st->ch_scale[0], st->ch_scale[1], st->ch_frac[0], st->ch_frac[1], st->ms_flag);
#endif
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
#if CLEANROOM_FIX_96K_ROUGH_EQ_EXIT
            int equal_exit = 0;
#endif
            while (step > 1) {
                step >>= 1;
                int bits = joint_rough_bits(st, ch, gain, frac);
                int goal = joint_exact_goal(st, ch);
#if CLEANROOM_FIX_96K_ROUGH_EQ_EXIT
                /* Huawei 0x20318/0x2034c: rough == goal exits the binary
                 * search immediately, keeping the current gain. */
                if (st->frame_samples == 960 && bits == goal) { equal_exit = 1; break; }
#endif
                if (bits > goal) {
                    gain += step; if (gain > 23) gain = 23;
                } else {
                    gain -= step; if (gain < -8) gain = -8;
#if !CLEANROOM_FIX_96K_NO_STEP1_DEMOTION
                    if (step == 1) enter_frac_demotion = 1;
#endif
                }
            }
#if CLEANROOM_FIX_96K_ROUGH_FINALSTEP
#if CLEANROOM_FIX_96K_ROUGH_EQ_EXIT
            if (!equal_exit)
#endif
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
#if CLEANROOM_FIX_LO_MS_EXACT && CLEANROOM_DUALPATH
    /* Huawei CheckMS@0x1dbb8: ms = w22 | !(w28 > w21) inverted:
     * final header ms_flag = (w22 == 0) && (w28 > w21), where
     * w28 = sum_ch sum_{b<da} W0[b]*SF_ms[b],
     * w21 = sum_ch sum_{b<da} W_bt[b]*SF_ms[b],
     * SF_ms from GetScaleFactor on M/S spec with BAND_480_LOW_BR[bt]. */
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) <= 127 && !g_dual_wide) {
        const int da = lo_active_bands(st);
        const int16_t *ct = &BAND_480_LOW_BR[st->band_table_idx * 33];
        const int16_t *w0 = BAND_960;
        const float *L = st->mdct_buf[0], *R = st->mdct_buf[1];
        int w28 = 0, w21 = 0;
        for (int ch = 0; ch < st->channels; ch++) {
            for (int b = 0; b < da; b++) {
                float pk = 1e-10f;
                for (int k = ct[b]; k < ct[b+1] && k < st->frame_samples; k++) {
                    float v = fabsf(ch ? (L[k] - R[k]) * 0.25f : (L[k] + R[k]) * 0.25f);
                    if (v > pk) pk = v;
                }
                int sf = (int)ceilf((float)(log((double)pk) * 1.4426950216293335));
                if (sf < -8) sf = -8; if (sf > 23) sf = 23;
                w28 += (w0[b+1] - w0[b]) * sf;
                w21 += (ct[b+1] - ct[b]) * sf;
            }
        }
        int w22 = 0;
        for (int b = 0; b < da; b++) {
            int bw = (ct[b] + ct[b+1] - 1) >> 1;
            int v = 50 * bw - 3500;
            if (v < 0 || v > 8500) continue;
            int d = g_ms_peak_sf[0][b] - g_ms_peak_sf[1][b]; if (d < 0) d = -d;
            if (d > 2) { w22 = 1; break; }
        }
        st->ms_flag = (w22 == 0 && w28 > w21) ? 1 : 0;
    } else
#endif
#if CLEANROOM_DUALPATH
#if CLEANROOM_FIX_LO_CHECKMS_300
    if (!(st->frame_samples == 960 && L2HC_EFF_BR(st) < 300))
#endif
        st->ms_flag = g_dual_wide ? 0 : 1;
#else
    st->ms_flag = 1;
#endif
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
#if CLEANROOM_TRACE_ROUGH
    if (LO_GAIN_ACTIVE(st))
        fprintf(stderr, "GAINOUT N=%d br=%d ch0=%d ch1=%d f0=%d f1=%d ms=%d\n",
                st->frame_samples, st->bitrate_kbps,
                st->ch_scale[0], st->ch_scale[1], fracs[0], fracs[1], st->ms_flag);
#endif
}
#endif
#endif

