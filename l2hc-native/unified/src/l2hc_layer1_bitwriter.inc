static void bw_init(L2hcBitWriter *w) {
    memset(w->words, 0, sizeof(w->words));
    w->word_idx = 0;
    w->bits_left = 64;
    w->total_bits = 0;
}

#if CLEANROOM_TRACE_BITS
uint64_t g_trace_val[4000]; int g_trace_len[4000]; int g_trace_n=0;
#endif
static void bw_write(L2hcBitWriter *w, uint64_t val, int nbits) {
    if (nbits <= 0) return;
#if CLEANROOM_TRACE_BITS
    if (g_pack_trace_on && g_trace_n < 4000) { g_trace_val[g_trace_n]=val; g_trace_len[g_trace_n]=nbits; g_trace_n++; }
#endif
#if CLEANROOM_TRACE_PACKBITS
    if (g_pack_trace_on && w->total_bits >= 1580)
        fprintf(stderr, "PB @%d n=%d v=%llx\n", w->total_bits, nbits,
                (unsigned long long)(val & ((nbits == 64) ? ~0ULL : ((1ULL << nbits) - 1ULL))));
#endif
    w->total_bits += nbits;
    val &= (nbits == 64) ? ~0ULL : ((1ULL << nbits) - 1ULL);
    if (w->bits_left >= nbits) {
        w->bits_left -= nbits;
        w->words[w->word_idx] |= (val << w->bits_left);
    } else {
        int top = w->bits_left;
        int bot = nbits - top;
        w->words[w->word_idx] |= (val >> bot);
        w->word_idx++;
        w->bits_left = 64 - bot;
        w->words[w->word_idx] = (val << w->bits_left);
    }
}

static void bw_flush(L2hcBitWriter *w, uint8_t *out, int target_bytes) {
    int byte_idx = 0;
    for (int i = 0; byte_idx < target_bytes; i++) {
        uint64_t word = w->words[i];
        for (int b = 7; b >= 0 && byte_idx < target_bytes; b--) {
            out[byte_idx++] = (uint8_t)(word >> (b * 8));
        }
    }
}

/* Global MDCT precomputed tables */
static float *g_cos_table_240 = NULL;
static float *g_cos_table_480 = NULL;
static float *g_cos_table_960 = NULL;
#if CLEANROOM_FIX_96K_MDCT_ACC >= 2
static double *g_cos_table_960_d = NULL;
#endif

static void ensure_cos_tables(void) {
    if (!g_cos_table_240) {
        float *tbl = (float *)malloc(240 * 480 * sizeof(float));
        const double factor = M_PI / 240.0;
        for (int k = 0; k < 240; k++) {
            const double k_term = ((double)k + 0.5) * factor;
            for (int n = 0; n < 480; n++) {
                double angle = ((double)n + 0.5 + 120.0) * k_term;
                tbl[k * 480 + n] = (float)cos(angle);
            }
        }
        g_cos_table_240 = tbl;
    }
    if (!g_cos_table_480) {
        float *tbl = (float *)malloc(480 * 960 * sizeof(float));
        const double factor = M_PI / 480.0;
        for (int k = 0; k < 480; k++) {
            const double k_term = ((double)k + 0.5) * factor;
            for (int n = 0; n < 960; n++) {
                double angle = ((double)n + 0.5 + 240.0) * k_term;
                tbl[k * 960 + n] = (float)cos(angle);
            }
        }
        g_cos_table_480 = tbl;
    }
    if (!g_cos_table_960) {
        float *tbl = (float *)malloc(960 * 1920 * sizeof(float));
        const double factor = M_PI / 960.0;
        const double phase = (CLEANROOM_FIX_96K_PHASE != 0)
                           ? (double)CLEANROOM_FIX_96K_PHASE : 480.0;
        for (int k = 0; k < 960; k++) {
            const double k_term = ((double)k + 0.5) * factor;
            for (int n = 0; n < 1920; n++) {
                double angle = ((double)n + 0.5 + phase) * k_term;
                tbl[k * 1920 + n] = (float)cos(angle);
            }
        }
        g_cos_table_960 = tbl;
    }
#if CLEANROOM_FIX_96K_MDCT_ACC >= 2
    if (!g_cos_table_960_d) {
        double *tbl = (double *)malloc(960 * 1920 * sizeof(double));
        const double factor = M_PI / 960.0;
        const double phase = (CLEANROOM_FIX_96K_PHASE != 0)
                           ? (double)CLEANROOM_FIX_96K_PHASE : 480.0;
        for (int k = 0; k < 960; k++) {
            const double k_term = ((double)k + 0.5) * factor;
            for (int n = 0; n < 1920; n++) {
                double angle = ((double)n + 0.5 + phase) * k_term;
                tbl[k * 1920 + n] = cos(angle);
            }
        }
        g_cos_table_960_d = tbl;
    }
#endif
}

/*
 * MDCT normalization matches original libl2hc:
 * In dct4_apply: 1/sqrt(N/2)
 * In CodecTypeCheckGetMdctValues / Mdct_00132d40:
 * Net normalization factor matches reference libl2hc: sqrt(2.0 / N) = 1 / sqrt(N/2).
 */
#if CLEANROOM_FIX_48K_HW_MDCT_FFT
static int g_use_hw_mdct480 = 0;
#endif
static inline void compute_fast_mdct(const float *in_2n, float *out_n, int N) {
#if CLEANROOM_FIX_48K_HW_MDCT_FFT
    if (N == 480 && g_use_hw_mdct480) {
        float fft_out[480];
        hw_mdct480(fft_out, in_2n);
        const float invf = (float)(2.0 / sqrt(960.0));
        for (int k = 0; k < 480; k++) out_n[k] = fft_out[k] * invf;
        return;
    }
#endif
#if CLEANROOM_FIX_96K_MDCT_FFT
    if (N == 960) {
        float fft_out[960];
        hw_mdct960(fft_out, in_2n, HW960_TW);
        if (CLEANROOM_FIX_96K_MDCT_FFT_MODE == 0) {
            /* Match clean cos-mdct (norm 2/N) scaling: fft_out / sqrt(480) */
            const double inv = (1.0 / sqrt(480.0)) *
                (1.0 + (double)CLEANROOM_FIX_96K_MDCT_FFT_TWEAK_PPM * 1e-6);
            for (int k = 0; k < 960; k++) out_n[k] = (float)(fft_out[k] * inv);
        } else if (CLEANROOM_FIX_96K_MDCT_FFT_MODE == L2HC_FFTMDCT_MODE10) {
            /* Huawei spec*2 via single float multiply: fft_out * f32(1/sqrt480). */
            const float invf = (float)(1.0 / sqrt(480.0));
            for (int k = 0; k < 960; k++) out_n[k] = fft_out[k] * invf;
        } else {
            /* Huawei quant spec directly: fft_out * s20, s20 = 1/sqrt(1920) */
            const double s20 = 1.0 / sqrt(1920.0);
            for (int k = 0; k < 960; k++) out_n[k] = (float)(fft_out[k] * s20);
        }
        return;
    }
#endif
    const float *tbl = (N == 960) ? g_cos_table_960 : ((N == 240) ? g_cos_table_240 : g_cos_table_480);
    const int stride = 2 * N;
    float norm = 2.0f / (float)N; /* Exact MDCT scale matches CodecTypeCheckGetMdctValues */
#if CLEANROOM_FIX_96K_NORM
    if (N == 960) {
        #if CLEANROOM_FIX_96K_NORM == 1
            norm = 1.0f / sqrtf((float)N / 2.0f);   /* comment claim, x21.9 */
        #elif CLEANROOM_FIX_96K_NORM == 2
            norm = (2.0f / (float)N) * 2.0f;         /* x2 */
        #elif CLEANROOM_FIX_96K_NORM == 3
            norm = (2.0f / (float)N) * 0.5f;         /* /2 */
        #elif CLEANROOM_FIX_96K_NORM == 4
            norm = 1.0f / sqrtf((float)N);           /* 1/sqrt(N), x15.5 */
        #elif CLEANROOM_FIX_96K_NORM == 5
            norm = (2.0f / (float)N) * 0.25f;         /* /4 */
        #elif CLEANROOM_FIX_96K_NORM == 6
            norm = (2.0f / (float)N) * 0.125f;        /* /8 */
        #elif CLEANROOM_FIX_96K_NORM == 7
            norm = (2.0f / (float)N) * 0.0625f;       /* /16 */
        #elif CLEANROOM_FIX_96K_NORM == 8
            norm = (2.0f / (float)N) * 0.03125f;      /* /32 */
        #elif CLEANROOM_FIX_96K_NORM == 9
            norm = 1.0f / sqrtf(2.0f * (float)N);     /* Huawei T2F s20=1/sqrt(2N), x10.95 */
        #endif
    }
#endif
#if CLEANROOM_FIX_96K_MDCT_ACC > 0
    if (N == 960) {
        for (int k = 0; k < N; k++) {
#if CLEANROOM_FIX_96K_MDCT_ACC == 2
            const double *row = &g_cos_table_960_d[k * stride];
            double dsum = 0.0;
            #pragma GCC unroll 8
            for (int n = 0; n < stride; n++) dsum += (double)in_2n[n] * row[n];
            out_n[k] = (float)(dsum * (double)norm);
#elif CLEANROOM_FIX_96K_MDCT_ACC == 5
            const float *row = &tbl[k * stride];
            float sum = 0.0f;
            #pragma GCC unroll 8
            for (int n = 0; n < stride; n++) sum = fmaf(in_2n[n], row[n], sum);
            out_n[k] = sum * norm;
#elif CLEANROOM_FIX_96K_MDCT_ACC == 3
            const float *row = &tbl[k * stride];
            long double lsum = 0.0L;
            #pragma GCC unroll 8
            for (int n = 0; n < stride; n++) lsum += (long double)in_2n[n] * (long double)row[n];
            out_n[k] = (float)(lsum * (long double)norm);
#elif CLEANROOM_FIX_96K_MDCT_ACC == 4
            const double *row = &g_cos_table_960_d[k * stride];
            long double lsum = 0.0L;
            #pragma GCC unroll 8
            for (int n = 0; n < stride; n++) lsum += (long double)in_2n[n] * (long double)row[n];
            out_n[k] = (float)(lsum * (long double)norm);
#else
            const float *row = &tbl[k * stride];
            double dsum = 0.0;
            #pragma GCC unroll 8
            for (int n = 0; n < stride; n++) dsum += (double)in_2n[n] * (double)row[n];
            out_n[k] = (float)(dsum * (double)norm);
#endif
        }
        return;
    }
#endif
    for (int k = 0; k < N; k++) {
        const float *row = &tbl[k * stride];
        float sum = 0.0f;
        #pragma GCC unroll 8
        for (int n = 0; n < stride; n++) {
            sum += in_2n[n] * row[n];
        }
        out_n[k] = sum * norm;
    }
}

/* Encoder state.
 *
 * Interface alignment (dev refactor): Huawei's L2hcInitOnlyEncoder allocates
 * typed vector workspaces — Ivec (int), Svec (short), Cvec (complex/float
 * spectrum), Fvec (float), Dvec (double). Each field below is annotated with
 * the Huawei container it corresponds to. Field ORDER and TYPES are kept
 * byte-identical to the pre-refactor baseline on purpose: reordering would
 * change struct layout / emitted offsets and break the release-SO md5 guard.
 * These annotations are documentation only (zero codegen impact).
 */
typedef struct {
    /* config/header — Huawei SetParam / InitHeaderParam */
    uint32_t magic;
    uint32_t sample_rate;
    int16_t  bps;
    int16_t  channels;
    int16_t  frame_samples;
    int16_t  bitrate_kbps;

    int target_frame_bytes;   /* Ivec: frame budget from rate/N */
    int target_frame_bits;

    /* Fvec: overlap-add input history */
    float prev_samples[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];

    /* Cvec: analysis spectrum + quantized spectrum */
    float mdct_buf[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    int32_t q_mdct[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    /* Svec: signs, scale factors, bit depths, quant scales */
    int16_t q_sign[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    int16_t scale_factors[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
    int16_t bit_depths[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
    int16_t quant_scale[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
#if CLEANROOM_FIX_LO_SNS_PSY
    /* Huawei MdctSNS1-derived psy offsets, computed from scale_factors. */
    int16_t psy_calc[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
    uint8_t psy_calc_valid;
#endif

#if CLEANROOM_FIX_96K_SCALESEARCH
    int ch_scale[L2HC_MAX_CHANNELS];  /* Ivec: per-channel psy scale (Huawei) */
#endif
#if CLEANROOM_FIX_96K_CHTABLE || CLEANROOM_FIX_96K_HWSF
    int ch_table[L2HC_MAX_CHANNELS];  /* Ivec: per-channel band table index */
    int ch_frac[L2HC_MAX_CHANNELS];   /* Ivec: per-channel frac for CTRL2 */
#endif
    /* Ivec: coding decisions (Huawei EncIndex) */
    int ms_flag;
    int global_gain;
    int frac_gain;
    int band_table_idx;
    int diff_sf_flag;
    /* Ivec: Huffman table indices (Huawei L2hcInitEncIndex) */
    int t1_idx[L2HC_MAX_CHANNELS];
    int t2_idx[L2HC_MAX_CHANNELS];
    int t4_idx[L2HC_MAX_CHANNELS];

    const float *window;     /* Fvec: MDCT analysis window */
} L2hcEncoderState;

#define L2HC_MAGIC 0x49825349

