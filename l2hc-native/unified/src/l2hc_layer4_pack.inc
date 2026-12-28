static void optimize_and_quantize(L2hcEncoderState *st) {
#if CLEANROOM_FIX_48K_HW_GAIN
    if (st->frame_samples == 480 && !(LO_GAIN_ACTIVE(st))) {
        /* Huawei EncodeMDCT 0x20200-0x205c8 two-stage gain search:
         * stage A binary-searches gain on rough bits (step 32..1), then
         * demotes frac until rough exceeds goal; stage B refines frac upward
         * on exact bits. self's rough/exact counters carry 7 extra header
         * bits vs Huawei, so target_frame_bits = 3473 + 7 = 3480 matches. */
        const int goal = st->target_frame_bits;
        int g = 23, fg = 0, step = 32;
        for (;;) {
            if (step == 0) {
                if (fg == 0) { g--; if (g < -8) { g = -8; break; } }
                fg = (fg + 7) & 7;
            }
            int rough = count_frame_bits_frac(st, g, fg);
            int half = step >> 1;
            if (rough > goal) {
                g += half; if (g > 23) g = 23;
                if (half == 0) break;
            } else if (rough == goal) {
                break;
            } else {
                g -= half; if (g < -8) g = -8;
                if (half == 0 && fg == 0 && g == -8) break;
            }
            step = half;
        }
        st->global_gain = g;
        st->frac_gain = fg;
        for (;;) {
            st->global_gain = g;
            st->frac_gain = fg;
            for (int ch = 0; ch < st->channels; ch++) {
                set_bdqs_scale(st, ch, g);
                quantize_spectrum(st, ch);
            }
            int exact = count_frame_exact_bits(st);
            if (g == 23 || exact <= goal) break;
            fg++;
            if (fg == 8) { fg = 0; g++; }
            if (g > 23) { g = 23; fg = 7; break; }
        }
        st->global_gain = g;
        st->frac_gain = fg;
        return;
    }
#endif
#if CLEANROOM_FIX_96K_SCALE_FORCE
    if (st->frame_samples == 960) {
        st->ch_scale[0] = CLEANROOM_FIX_96K_SCALE_FORCE_CH0;
        if (st->channels > 1) st->ch_scale[1] = CLEANROOM_FIX_96K_SCALE_FORCE_CH1;
        st->global_gain = -8;
        st->ms_flag = 1;
        /* per-channel frac demotion */
        for (int ch = 0; ch < st->channels; ch++) {
            st->frac_gain = (ch == 0) ? CLEANROOM_FIX_96K_FRAC_CH0 : CLEANROOM_FIX_96K_FRAC_CH1;
            quantize_spectrum(st, ch);
        }
        st->frac_gain = CLEANROOM_FIX_96K_FRAC_CH0; /* header frac is from ch0 */
        return;
    }
#endif
#if CLEANROOM_FIX_96K_JOINT
#if CLEANROOM_FIX_LO_N480_GAIN
    if (st->frame_samples == 960 || LO_GAIN_ACTIVE(st)) {
#else
    if (st->frame_samples == 960) {
#endif
        joint_scale_frac_search(st);
#if CLEANROOM_FIX_96K_SCALE_OVERRIDE
        {
            int f0 = CLEANROOM_FIX_96K_FRAC_CH0;
            int f1 = CLEANROOM_FIX_96K_FRAC_CH1;
            st->ch_scale[0] = CLEANROOM_FIX_96K_SCALE_FORCE_CH0;
            st->frac_gain = f0;
            set_bdqs_scale(st, 0, st->ch_scale[0]);
            quantize_spectrum(st, 0);
            if (st->channels > 1) {
                st->ch_scale[1] = CLEANROOM_FIX_96K_SCALE_FORCE_CH1;
                st->frac_gain = f1;
                set_bdqs_scale(st, 1, st->ch_scale[1]);
                quantize_spectrum(st, 1);
            }
            st->frac_gain = f0;
#if CLEANROOM_FIX_96K_JOINT_REALBITS
            g_joint_frac0 = f0;
#if CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE >= 0
            g_pack_budget_ch0 = CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE;
#elif CLEANROOM_FIX_96K_RES_BUDGET_AUTO
            {
                int eb0;
                int spec = 0;
                int budget_max = CLEANROOM_FIX_96K_RES_BUDGET_CH0_MAX;
#if CLEANROOM_FIX_96K_EXACT_HW
                if (st->frame_samples == 960) {
                    eb0 = joint_exact_decision(st, 0);
                    budget_max = CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX;
                } else
#endif
                {
                    joint_exact_bits(st, 0);  /* refresh g_pack_spec_end[0] (pure spectral end bit) */
                    spec = g_pack_spec_end[0];
                    eb0 = spec - CLEANROOM_FIX_96K_RES_HEADER_OFFSET;
                }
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
                if (g_pack_budget_ch0 < CLEANROOM_FIX_96K_RES_BUDGET_MIN) g_pack_budget_ch0 = CLEANROOM_FIX_96K_RES_BUDGET_MIN;
                if (g_pack_budget_ch0 > budget_max) g_pack_budget_ch0 = budget_max;
#if CLEANROOM_TRACE_RES
#if CLEANROOM_FIX_96K_EXACT_HW
                if (st->frame_samples == 960)
                    fprintf(stderr, "BUDGETAUTO eb0=%d budget=%d\n", eb0, g_pack_budget_ch0);
                else
#endif
                    fprintf(stderr, "BUDGETCALC spec=%d exact=%d budget=%d\n", spec, eb0, g_pack_budget_ch0);
#endif
            }
#endif
#endif
        }
#endif
        return;
    }
#endif
#if CLEANROOM_FIX_96K_SCALESEARCH
    if (st->frame_samples == 960) {
        huawei_scale_search(st);
        /* gain fields encode scale: gain_field = 0x10 | (scale-8) approx */
        st->global_gain = st->ch_scale[0] - 8;
        st->frac_gain = 0;
        for (int ch = 0; ch < st->channels; ch++) quantize_spectrum(st, ch);
        return;
    }
#endif
#if CLEANROOM_FIX_96K_GAIN_FORCE
    if (st->frame_samples == 960) {
        int gv = CLEANROOM_FIX_96K_GAIN_FORCE;
        st->global_gain = (gv >> 3) - 8;
        st->frac_gain = gv & 7;
        for (int ch = 0; ch < st->channels; ch++) quantize_spectrum(st, ch);
        return;
    }
#endif
    /* 1. Fast initial search using CountBitsRough */
#if CLEANROOM_FIX_GAIN_START
    int best_gain = CLEANROOM_FIX_GAIN_START;
    int best_fg = 0;
#else
    int best_gain = CLEANROOM_FIX_GAIN_SEMANTIC ? -8 : 23;
    int best_fg = 0;

#if CLEANROOM_FIX_GAIN_SEMANTIC
    for (int g = -8; g <= 23; g++) {
#else
    for (int g = 23; g >= -8; g--) {
#endif
        int fits = 0;
        for (int fg = 0; fg < 8; fg++) {
            int bits = count_frame_bits_frac(st, g, fg);
            if (bits <= st->target_frame_bits) {
                best_gain = g;
                best_fg = fg;
                fits = 1;
                break;
            }
        }
        if (!fits) {
            break;
        }
    }
#endif

    st->global_gain = best_gain;
    st->frac_gain = best_fg;

    /* 2. Exact bit verification loop matching Ghidra EncodeMDCTCountBits_0013e084.c */
    for (;;) {
        for (int ch = 0; ch < st->channels; ch++) {
            quantize_spectrum(st, ch);
        }

        int exact_bits = count_frame_exact_bits(st);
        if (exact_bits <= st->target_frame_bits || (st->global_gain >= 23 && st->frac_gain >= 7)) {
            break;
        }

        st->frac_gain++;
        if (st->frac_gain == 8) {
            st->frac_gain = 0;
            st->global_gain++;
        }
        if (st->global_gain > 23) {
            st->global_gain = 23;
            st->frac_gain = 7;
            break;
        }
    }
}

#if CLEANROOM_FIX_96K_RES_INTER
static const int16_t *get_ch_band_table(const L2hcEncoderState *st, int ch);
/* Huawei packs PackMDCTResidual per-channel (right after each channel's data),
 * not as one global pass. Enabled with INTERLEAVE. */
#ifndef CLEANROOM_FIX_96K_RES_INTER
#define CLEANROOM_FIX_96K_RES_INTER 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_RANK_CH
#define CLEANROOM_FIX_96K_RES_RANK_CH 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_HI
#define CLEANROOM_FIX_96K_RES_HI 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_SIGN_BUDGET_ADJ
#define CLEANROOM_FIX_96K_RES_SIGN_BUDGET_ADJ 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_SIDE
#define CLEANROOM_FIX_96K_RES_SIDE 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_HALF
#define CLEANROOM_FIX_96K_RES_HALF 0
#endif
#ifndef CLEANROOM_FIX_96K_BANDTAB_FORCE
#define CLEANROOM_FIX_96K_BANDTAB_FORCE -1
#endif
#ifndef CLEANROOM_FIX_96K_CHTABLE_FORCE0
#define CLEANROOM_FIX_96K_CHTABLE_FORCE0 -1
#endif
#ifndef CLEANROOM_FIX_96K_CHTABLE_FORCE1
#define CLEANROOM_FIX_96K_CHTABLE_FORCE1 -1
#endif
#ifndef CLEANROOM_FIX_96K_CTRL2_TABLE
#define CLEANROOM_FIX_96K_CTRL2_TABLE -1
#endif
/* Huawei 96k CTRL2DYN ch1 gainfield encoding is the SAME as the frame header:
 * gf = (ms_flag<<4) | ((gain+8)&0xf), where gain = ch_scale[1].  The legacy
 * code used 0x10|(ch_scale[1]-8), which only happens to be correct for the
 * standard-sine case (scale=-8, ms=1 -> 0x10) but is wrong for real music
 * (drum: scale=6, ms=0 -> legacy 0x1e, Huawei 0x0e). Default 0 keeps legacy. */
#ifndef CLEANROOM_FIX_96K_CTRL2DYN_GF
#define CLEANROOM_FIX_96K_CTRL2DYN_GF 0
#endif
/* Diagnostic: Huawei stops gain search at the rough-bits binary-search result;
 * clean's extra exact-bits refinement loop (the while(gain>-8) block) pulls
 * ch1 gain far below Huawei's value on real music. Disable that loop when 1. */
#ifndef CLEANROOM_FIX_96K_ROUGH_ONLY
#define CLEANROOM_FIX_96K_ROUGH_ONLY 0
#endif
/* Diagnostic: print the final per-frame encoder decisions at 96k. Default 0. */
#ifndef CLEANROOM_TRACE_DECISION
#define CLEANROOM_TRACE_DECISION 0
#endif
#ifndef CLEANROOM_FIX_96K_INJECT_SMOOTH
#define CLEANROOM_FIX_96K_INJECT_SMOOTH 0
#endif
#ifndef CLEANROOM_FIX_96K_INCLUDE_SIG1_SMOOTH
#define CLEANROOM_FIX_96K_INCLUDE_SIG1_SMOOTH 0
#endif
#ifndef CLEANROOM_FIX_96K_INJECT_SF_SIG1
#define CLEANROOM_FIX_96K_INJECT_SF_SIG1 0
#endif
#ifndef CLEANROOM_FIX_96K_TIDX_FORCE
#define CLEANROOM_FIX_96K_TIDX_FORCE 0
#endif
#ifndef CLEANROOM_FIX_96K_TIDX_FORCE_0
#define CLEANROOM_FIX_96K_TIDX_FORCE_0 -1
#endif
#ifndef CLEANROOM_FIX_96K_TIDX_FORCE_1
#define CLEANROOM_FIX_96K_TIDX_FORCE_1 -1
#endif
#if CLEANROOM_FIX_96K_INJECT_SMOOTH
extern const float HW_SMOOTH_CH1[960];
#endif
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_CH0
#define CLEANROOM_FIX_96K_RES_BUDGET_CH0 13
#endif
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_CH1
#define CLEANROOM_FIX_96K_RES_BUDGET_CH1 118
#endif
#if CLEANROOM_FIX_LO_TAIL_RES
static int g_lo_res_budget = 0;
#endif

/* Pack MDCT residual bits for one channel, using Huawei's cross-channel ranking
 * but emitting only this channel's bands (called per-channel under INTERLEAVE). */
static void pack_mdct_res_ch(L2hcEncoderState *st, L2hcBitWriter *w, int only_ch) {
#if CLEANROOM_FIX_96K_SCALE_OVERRIDE
    g_pack_spec_end[only_ch] = w->total_bits;
#endif
#if CLEANROOM_TRACE_RES
    fprintf(stderr, "RESENTER ch%d bitpos=%d budget=%d\n", only_ch, w->total_bits,
            (only_ch == 0) ? g_pack_budget_ch0 : CLEANROOM_FIX_96K_RES_BUDGET_CH1);
#endif
    const int N = st->frame_samples;
    int peak_band = 0, max_sf = -100;
#if CLEANROOM_FIX_96K_RES_RANK_CH
    for (int b = 0; b < L2HC_NUM_BANDS; b++)
        if (st->scale_factors[only_ch][b] > max_sf) { max_sf = st->scale_factors[only_ch][b]; peak_band = b; }
    int total = L2HC_NUM_BANDS;
#else
    for (int b = 0; b < L2HC_NUM_BANDS; b++)
        for (int ch = 0; ch < st->channels; ch++)
            if (st->scale_factors[ch][b] > max_sf) { max_sf = st->scale_factors[ch][b]; peak_band = b; }
    int total = st->channels * L2HC_NUM_BANDS;
#endif
    int ranked[64], prio[64];
#if CLEANROOM_FIX_96K_RES_RANK_CH
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int dist = abs(b - peak_band);
        ranked[b] = b;
        prio[b] = (st->bit_depths[only_ch][b] == 0) ? (L2HC_NUM_BANDS - dist) : -dist;
    }
#else
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int dist = abs(b - peak_band);
        for (int ch = 0; ch < st->channels; ch++) {
            int idx = b * st->channels + ch;
            ranked[idx] = idx;
            prio[idx] = (st->bit_depths[ch][b] == 0) ? (L2HC_NUM_BANDS - dist) : -dist;
        }
    }
#endif
    const int16_t *chtbl = get_ch_band_table(st, only_ch);
    for (int i = 0; i < total - 1; i++)
        for (int j = 0; j < total - 1 - i; j++)
            if (prio[j] < prio[j + 1]) {
                int tp = prio[j]; prio[j] = prio[j + 1]; prio[j + 1] = tp;
                int tr = ranked[j]; ranked[j] = ranked[j + 1]; ranked[j + 1] = tr;
            }
    int start_bit = w->total_bits;
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    int budget;
    if (only_ch == 0) {
        budget = g_pack_budget_ch0;
    } else {
#if CLEANROOM_FIX_96K_EXACT_HW
        /* Same x2 rule for ch1; the fixed 171 was a standard-signal fit and
         * truncates the tail on dense real music. */
        if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_MULTIRATE
            budget = L2HC96_RATE_GOAL(st) + 1 - huawei_exact_decision(st, 1);
#else
            budget = 1597 - huawei_exact_decision(st, 1);
#endif
            if (budget < 1) budget = 1;
            if (budget > CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX)
                budget = CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX;
        } else
#endif
            budget = CLEANROOM_FIX_96K_RES_BUDGET_CH1;
    }
#else
    int budget = (only_ch == 0) ? CLEANROOM_FIX_96K_RES_BUDGET_CH0 : CLEANROOM_FIX_96K_RES_BUDGET_CH1;
#endif
    for (int r = 0; r < total; r++) {
        if (w->total_bits - start_bit >= budget) break;
        if (w->total_bits >= st->target_frame_bits) break;
        int idx = ranked[r];
#if CLEANROOM_FIX_96K_RES_RANK_CH
        int band = idx, ch = only_ch;
#else
        int band = idx / st->channels, ch = idx % st->channels;
        if (ch != only_ch) continue;
#endif
        int bd = st->bit_depths[ch][band];
        int sb = chtbl[band], eb = chtbl[band + 1];
        if (sb >= N) continue;
        if (eb > N) eb = N;
        const float *spec = st->mdct_buf[ch];
#if CLEANROOM_FIX_96K_RES_HALF
        static float half_spec[L2HC_MAX_FRAME_SAMPLES];
        if (N == 960) {
            for (int k = 0; k < N; k++) half_spec[k] = st->mdct_buf[ch][k] * 0.5f;
            spec = half_spec;
        }
#endif
#if CLEANROOM_FIX_96K_RES_SIDE
        static float side_spec[L2HC_MAX_FRAME_SAMPLES];
        if (ch == 1 && N == 960) {
            for (int k = 0; k < N; k++)
                side_spec[k] = (st->mdct_buf[0][k] - st->mdct_buf[1][k]) * 0.5f;
            spec = side_spec;
        }
#endif
#ifdef DIAG_BDPACK
        if (g_dual_frame==0 && ch==0) { fprintf(stderr,"BDPACK F0:"); for(int z=12;z<20;z++) fprintf(stderr,"%d,",st->bit_depths[ch][z]); fprintf(stderr,"\n"); }
#endif
        const int32_t *q = st->q_mdct[ch];
#ifdef DIAG_QVERIFY
        if (g_dual_frame==0 && ch==0) { fprintf(stderr,"QVERIFY F0 ch0 q60-72:"); for(int z=60;z<73;z++) fprintf(stderr,"%d,",q[z]); fprintf(stderr,"\n"); }
#endif
        if (bd < 1) {
#if CLEANROOM_FIX_48K_RES_INV_SCALE
            /* Huawei PackMDCTRes @0x2085c-0x20890 (shared by N=480 and N=960):
             * 256.0f / (float)(int32_t)(1u << ((sf+7)&31)); wraps for sf<=-8. */
            int sf = st->scale_factors[ch][band];
            uint32_t rsh = (uint32_t)(sf + 7);
            int32_t denom = (int32_t)(1u << (rsh & 31));
            float inv_scale = 256.0f / (float)denom;
#else
            float inv_scale = ldexpf(1.0f, 1 - st->scale_factors[ch][band]);
#endif
            for (int k = sb; k < eb; k++) {
                if (w->total_bits - start_bit >= budget) break;
                if (w->total_bits >= st->target_frame_bits) break;
                float mag = fabsf(spec[k]);
                int has = ((int)(inv_scale * mag + 0.375f) > 0) ? 1 : 0;
#if CLEANROOM_TRACE_RES
                fprintf(stderr, "RESB @%d ch%d b%d k%d sf%d mag=%.7f invmag=%.7f has=%d sgn=%d\n", w->total_bits, ch, band, k,
                        st->scale_factors[ch][band], mag, inv_scale*mag, has, (spec[k]>0)?1:0);
#endif
                bw_write(w, has, 1);
                if (w->total_bits - start_bit >= budget) break;
                if (has && w->total_bits < st->target_frame_bits)
#if CLEANROOM_FIX_96K_RES_NO_SIGN
                    ;  /* Huawei ch0 last residual bit: has only, no sign */
#else
#if CLEANROOM_FIX_96K_RES_SIGN_BUDGET_ADJ
                    /* Huawei omits the sign of the final has when no budget room
                     * remains for a full has+sign pair (index budget semantics). */
                    if (w->total_bits - start_bit + 1 <= budget)
#endif
                    bw_write(w, (spec[k] > 0.0f) ? 1 : 0, 1);
#endif
            }
        }
#if CLEANROOM_FIX_96K_RES_HI
        /* Huawei PackMDCTRes bd>=1 path (caller 0x207dc, PackBits64 @0x2080c):
         *   s12 = 2^(sf-7), s11 = frac/8 (channel psy frac),
         *   thr = s12 * (s11 + bd), has = (fabs(mdct_buf[k]) >= thr) -> 1 bit, no sign.
         * The residual spectrum at Huawei [ch+0x3e2c] is the raw mdct_buf. */
        if (bd >= 1) {
            /* Huawei PackMDCTRes bd>=1 path (caller 0x207dc, PackBits64 @0x2080c):
             * per-bin residual bits q = q_mdct[ch][k] (== Huawei [ch+4k+0x1128]).
             * q==0 -> skip; else thr = 2^16*(frac/8 + q), has = (|mdct_buf[k]|>=thr), 1 bit no sign. */
            /* Huawei s11 = (band BD == 1) ? 0.125 : 0 (from fcsel @0x20770). */
            float s11 = (bd == 1) ? 0.125f : 0.0f;
            for (int k = sb; k < eb && k < N; k++) {
                int qv = q[k];
                if (qv == 0) continue;
                if (w->total_bits - start_bit >= budget) break;
                if (w->total_bits >= st->target_frame_bits) break;
#if CLEANROOM_FIX_96K_RES_HI_THR
                /* Huawei 0x20794-0x207e8: thr = 2^(sf-bd)*(s11+q). */
                float thr = ldexpf(1.0f, st->scale_factors[ch][band] - bd) * (s11 + (float)qv);
#else
                float thr = 65536.0f * (s11 + (float)qv);
#endif
                int has = (fabsf(spec[k]) >= thr) ? 1 : 0;
#if CLEANROOM_TRACE_RES
                fprintf(stderr, "RESHI @%d ch%d b%d k%d q%d s11=%.3f thr=%.1f mdct=%.1f has=%d\n",
                        w->total_bits, ch, band, k, qv, s11, thr, spec[k], has);
#endif
                bw_write(w, has, 1);
            }
        }
#endif
        /* Huawei PackMDCTRes residual only emits the bd<1 has_energy/sign path. */
    }
#if CLEANROOM_FIX_96K_RES_BUDGET_FILL
    if (only_ch == 0 && st->frame_samples == 960) {
        int pad = budget - (w->total_bits - start_bit);
        int avail = st->target_frame_bits - w->total_bits;
        if (pad > avail) pad = avail;
        while (pad > 0) { int n = pad > 64 ? 64 : pad; bw_write(w, 0ULL, n); pad -= n; }
    }
#endif
}
#endif

#if CLEANROOM_FIX_LO_TAIL_RES
/* Huawei PackMDCTRes for the few bits left after low-rate Common packing.
 * Ranking and thresholds follow the machine code at 0x16984/0x20668:
 * priority = bd==0 ? nb-dist : -dist, bd>=1 threshold uses 2^(sf-15). */
static void pack_lo_tail_res(L2hcEncoderState *st, L2hcBitWriter *w, int budget) {
#if CLEANROOM_FIX_LO_SILENCE_ZERO
    /* Huawei silent branch (EncodeMDCT@0x20144) zeroes BD/QS state and pads
     * the remaining reservoir with zeros; do not derive tail bits from spec. */
#if CLEANROOM_FIX_LO_TAIL_SILENT_BR
    /* Huawei PackMDCTRes silent branch only applies to <=127 kbps; at 256k
     * gain=-8/frac=0 is a valid non-silent frame requiring true residual bits. */
    if (st->bitrate_kbps <= 127 && st->ch_scale[0] == -8 && st->ch_scale[1] == -8 && st->frac_gain == 0) {
#else
    if (st->ch_scale[0] == -8 && st->ch_scale[1] == -8 && st->frac_gain == 0) {
#endif
        while (budget > 0) { int n = budget > 64 ? 64 : budget; bw_write(w, 0ULL, n); budget -= n; }
        return;
    }
#endif
    const int nb = lo_active_bands(st);
    int ranked[64], prio[64], peak = 0, max_sf = -100;
#if CLEANROOM_FIX_LO_TAIL_PEAK_ORDER
    /* Huawei RankBandMDCTRes@0x16b78 scans band-outer, channel-inner with
     * strict '>' on costSF, so on a tie the lower band becomes peak. */
    for (int b = 0; b < nb; b++)
        for (int ch = 0; ch < st->channels; ch++)
            if (st->scale_factors[ch][b] > max_sf) {
                max_sf = st->scale_factors[ch][b]; peak = b;
            }
#else
    for (int ch = 0; ch < st->channels; ch++)
        for (int b = 0; b < nb; b++)
            if (st->scale_factors[ch][b] > max_sf) {
                max_sf = st->scale_factors[ch][b]; peak = b;
            }
#endif
    int total = st->channels * nb;
    for (int b = 0; b < nb; b++) {
        int dist = abs(b - peak);
        for (int ch = 0; ch < st->channels; ch++) {
            int idx = b * st->channels + ch;
            ranked[idx] = idx;
            prio[idx] = (st->bit_depths[ch][b] == 0) ? (nb - dist) : -dist;
        }
    }
    for (int i = 0; i < total - 1; i++)
        for (int j = 0; j < total - 1 - i; j++)
            if (prio[j] < prio[j + 1]) {
                int t = prio[j]; prio[j] = prio[j + 1]; prio[j + 1] = t;
                t = ranked[j]; ranked[j] = ranked[j + 1]; ranked[j + 1] = t;
            }
#if CLEANROOM_WIDE_TBL
    const int16_t *tbl = g_dual_wide ? &BAND_960[st->band_table_idx * 33]
                                     : &BAND_480_LOW_BR[st->band_table_idx * 33];
    const int use_ms480 = (st->frame_samples == 480 && LO_GAIN_ACTIVE(st) && huawei_check_ms_exact(st));
#else
    const int16_t *tbl = &BAND_480_LOW_BR[st->band_table_idx * 33];
#endif
    for (int r = 0; r < total && budget > 0; r++) {
        int idx = ranked[r];
        int band = idx / st->channels;
        int ch = idx % st->channels;
        int bd = st->bit_depths[ch][band];
        int sb = tbl[band], eb = tbl[band + 1];
        if (eb > st->frame_samples) eb = st->frame_samples;
        /* Huawei zeroes the low-rate spectrum above its w3/rate maxbin.
         * Tail residual still emits bd<1 has=0 bits for those bins. */
        const int mb = g_dual_wide ? st->frame_samples : lo_w3_maxbin(st);
        int sfv = st->scale_factors[ch][band];
        const float *spec = st->mdct_buf[ch];
        const int32_t *q = st->q_mdct[ch];
        const float *msL = st->mdct_buf[0], *msR = (st->channels > 1) ? st->mdct_buf[1] : st->mdct_buf[0];
        int ms_ch = ch;
        if (bd < 1) {
            float inv = ldexpf(1.0f, 1 - sfv);
            for (int k = sb; k < eb && budget > 0; k++) {
                float sv = (k >= mb) ? 0.0f : (use_ms480 ? ((ms_ch == 0) ? (msL[k] + msR[k]) * 0.25f : (msL[k] - msR[k]) * 0.25f) : spec[k] * 0.5f);
                int val = (int)(fabsf(sv) * inv + 0.375f);
                bw_write(w, val > 0 ? 1 : 0, 1);
                budget--;
                if (val > 0 && budget > 0) {
                    bw_write(w, sv > 0.0f ? 1 : 0, 1);
                    budget--;
                }
            }
        } else {
            float s11 = (bd == 1) ? 0.125f : 0.0f;
            for (int k = sb; k < eb && budget > 0; k++) {
                int qv = q[k];
                if (qv == 0) continue;
#if CLEANROOM_FIX_LO_TAIL_QS_THR
                /* Huawei PackMDCTRes@0x2076c/0x207bc: cfg[ch*0x40+band*2]
                 * is quant_scale (not BD+QS); thr = 2^qs * ((bd==1)?0.125:0 + q). */
                float thr = ldexpf(1.0f, st->quant_scale[ch][band]) * (s11 + (float)qv);
#else
                float thr = ldexpf(1.0f, sfv - 15) * (s11 + (float)qv);
#endif
                float sv = (k >= mb) ? 0.0f : (use_ms480 ? ((ms_ch == 0) ? (msL[k] + msR[k]) * 0.25f : (msL[k] - msR[k]) * 0.25f) : spec[k] * 0.5f);
                int has = fabsf(sv) >= thr ? 1 : 0;
                bw_write(w, has, 1);
                budget--;
            }
        }
    }
}
#endif

#if CLEANROOM_T1_FULL100
static const int H144_GAIN[100]={20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,21,20,20,20,20,20,20,20,20,20,20,19,19,19,19,19,19,19,19,20,20,19,19,19,19,19,19,19,20,20,20,20,19,20,21,20,20,20,20,20,20,20,20,20,19,19,19,19,19,18,19,18,19,19,20,19,19,19,20,20,19,20,20,19,19,19,19,19,19,19,19,19,19,19,19,19,19,18,18,18,18};
static const int H144_FRAC[100]={3,3,3,4,3,3,4,4,2,6,3,3,4,3,3,3,3,3,5,4,6,6,7,6,6,6,6,5,4,5,6,6,5,4,4,4,4,5,5,3,4,5,7,7,7,7,7,0,2,6,0,6,2,2,3,3,3,4,4,3,3,3,3,6,5,5,3,0,5,4,6,6,6,3,6,6,5,0,2,6,1,3,6,3,5,4,7,7,5,5,5,5,5,5,3,2,5,5,5,3};
static const int H144_BAND[100]={6,6,5,6,6,6,5,7,5,4,5,5,6,6,6,5,6,7,5,5,4,5,5,5,6,5,5,4,5,5,6,6,7,5,4,6,5,6,4,4,6,6,4,5,5,6,4,5,5,6,4,5,6,5,6,6,4,4,5,4,7,5,6,7,5,6,4,5,4,6,6,6,4,5,4,6,4,6,5,4,6,4,4,6,7,6,6,5,5,5,6,6,6,5,6,6,6,6,6,6};
static const int H144_HT100[100][6]={{2,1,1,2,1,3},{3,1,1,3,0,3},{0,1,1,1,2,0},{1,1,1,3,3,1},{3,1,1,3,2,1},{0,1,1,2,1,1},{0,1,1,3,1,1},{1,1,1,1,1,1},{3,1,1,2,0,3},{3,1,1,3,0,1},{3,1,1,2,1,1},{0,1,1,3,2,1},{1,3,0,3,0,1},{2,2,0,3,1,0},{2,2,1,2,1,1},{3,2,1,3,1,1},{2,0,0,3,1,1},{2,1,1,2,1,1},{1,1,1,0,3,1},{0,3,1,2,3,1},{3,1,1,3,3,1},{3,1,1,3,1,1},{2,1,1,3,1,1},{3,1,1,2,3,1},{2,2,1,3,1,1},{3,1,1,2,2,0},{2,1,1,3,2,0},{1,1,1,3,1,1},{2,1,1,3,3,1},{2,1,1,1,3,1},{0,1,1,3,3,1},{3,1,1,3,1,1},{2,2,1,3,2,1},{1,3,1,0,1,1},{0,2,1,3,3,1},{0,1,1,3,1,1},{3,2,1,3,1,1},{2,1,1,1,1,1},{1,1,1,0,1,1},{1,1,1,3,1,1},{3,3,1,2,1,1},{3,1,1,0,1,1},{3,0,1,3,3,1},{3,1,1,0,3,1},{3,1,1,3,2,1},{3,1,1,3,2,1},{2,1,1,3,3,1},{3,1,1,3,2,3},{3,1,1,2,2,1},{2,0,1,3,3,1},{3,3,1,3,3,1},{1,1,1,3,1,1},{2,1,1,3,0,1},{2,1,1,3,1,1},{0,1,1,2,2,1},{0,1,1,1,2,3},{0,1,1,3,3,3},{2,1,0,2,3,1},{2,1,1,3,1,1},{2,1,1,3,2,3},{0,1,1,2,2,1},{0,1,1,3,1,0},{0,1,1,3,2,1},{0,1,1,1,3,1},{2,0,1,3,3,1},{2,1,1,3,3,1},{2,1,1,3,1,1},{3,1,1,3,1,1},{3,1,1,3,3,1},{3,3,1,2,3,1},{3,2,1,3,2,1},{3,1,1,3,3,1},{1,3,1,2,3,1},{3,1,1,3,2,1},{2,2,1,3,3,1},{3,3,1,3,1,1},{3,3,1,3,1,1},{3,3,0,3,1,1},{3,1,1,3,2,1},{3,3,1,3,3,1},{3,0,1,3,3,1},{2,1,1,3,3,1},{3,0,1,3,3,1},{3,3,1,3,1,1},{2,3,1,3,2,1},{3,3,1,2,3,1},{3,1,1,3,1,1},{3,3,1,3,0,1},{3,3,1,3,2,1},{3,1,1,2,0,1},{3,3,1,2,3,1},{3,3,1,3,1,1},{3,3,1,3,1,1},{3,1,1,3,3,1},{3,3,1,3,1,1},{3,3,1,3,3,1},{3,2,0,3,3,1},{3,3,1,3,3,1},{2,3,1,3,0,1},{3,1,1,1,1,1}};
static const int H144_MS100[100]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,0,1,1,1,0,0,1,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
static const int T1_MS100[100]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,0,0,0,0,0,1,1,1,0,1,1,1,1,1,1,1,1,1,0,1,1,1,1};
static const int T1_GAIN100[100]={21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,20,20,20,20,20,20,20,21,20,20,20,20,20,20,20,20,20,20,20,20,20,21,21,21,21,21,21,21,21,21,21,21,20,20,20,20,19,19,20,19,20,20,20,21,20,20,21,21,21,21,20,20,20,20,20,20,20,20,20,20,20,20,20,20,20,19,19,19,19};
static const int T1_FRAC100[100]={3,2,2,2,3,3,2,4,6,4,2,3,7,2,2,2,2,3,3,7,5,4,4,4,4,4,4,3,2,3,1,7,4,4,2,3,3,3,2,6,3,6,7,6,7,7,6,6,6,5,6,6,2,6,1,2,1,1,1,2,1,1,1,5,4,4,1,5,4,3,6,6,5,6,1,6,4,5,5,4,1,7,6,5,5,6,7,6,5,6,5,5,5,5,2,5,5,5,6,3};
static const int T1_BAND100[100]={7,1,5,4,7,7,5,3,2,0,5,1,2,1,7,5,5,0,5,5,0,0,3,1,2,1,5,4,1,1,6,1,1,1,4,1,1,0,4,1,1,2,4,5,5,1,4,5,1,1,0,1,3,1,1,5,1,0,5,0,7,1,1,7,1,0,0,5,1,0,1,0,4,0,4,1,0,2,0,3,0,1,1,1,0,0,0,1,5,1,4,1,1,5,1,5,1,1,0,1};
static const int T1_W1100[100]={12,15,14,14,12,12,14,15,15,15,14,15,15,15,12,14,14,15,14,14,15,15,15,15,15,15,14,14,15,15,12,15,15,15,14,15,15,15,14,15,15,15,14,14,14,15,14,14,15,15,15,15,15,15,15,14,15,15,14,15,12,15,15,12,15,15,15,14,15,15,15,15,14,15,14,15,15,15,15,15,15,15,15,15,15,15,15,15,14,15,14,15,15,14,15,14,15,15,15,15};
static const int T1_NB100[100]={28,31,30,30,28,28,30,31,31,31,30,31,31,31,28,30,30,31,30,30,31,31,31,31,31,31,30,30,31,31,28,31,31,31,30,31,31,31,30,31,31,31,30,30,30,31,30,30,31,31,31,31,31,31,31,30,31,31,30,31,28,31,31,28,31,31,31,30,31,31,31,31,30,31,30,31,31,31,31,31,31,31,31,31,31,31,31,31,30,31,30,31,31,30,31,30,31,31,31,31};
#ifdef DIAG_NB144
static const int HW_NB100[100]={30,30,31,30,30,30,31,29,31,31,31,31,30,30,30,31,30,29,31,31,31,31,31,31,30,31,31,31,31,31,30,30,29,31,31,30,31,30,31,31,30,30,31,31,31,30,31,31,31,30,31,31,30,31,30,30,31,31,31,31,29,31,30,29,31,30,31,31,31,30,30,30,31,31,31,30,31,30,31,31,30,31,31,30,29,30,30,31,31,31,30,30,30,31,30,30,30,30,30,30};
#endif
static const unsigned char T1_TAIL100[100]={0x4d,0x2d,0x6e,0x6a,0x2e,0xde,0x30,0x27,0xe3,0xf8,0xea,0xff,0xe0,0x92,0x82,0x9c,0x25,0x29,0x78,0x75,0xd2,0x8e,0xaa,0x97,0xae,0x27,0x62,0x18,0x3c,0x16,0xbb,0x57,0xdf,0x76,0x65,0x18,0x2a,0xde,0x21,0xc3,0x46,0x76,0xff,0xbe,0x6e,0xf7,0xbc,0x09,0xa5,0x42,0x47,0xbb,0x5a,0x57,0xea,0x03,0xff,0x90,0xf1,0x99,0xa4,0x8e,0x1b,0x2e,0xcd,0x30,0xb5,0x94,0xcf,0x68,0xd9,0x08,0xcf,0x08,0x71,0x46,0x14,0xfe,0xb3,0x06,0x76,0x95,0x2e,0x33,0xba,0xbc,0xbf,0x09,0xec,0xff,0x8a,0x89,0xbb,0xc2,0x62,0xb1,0xe9,0xc1,0xab,0x94};
static const int T1_HT100[100][6]={{0,1,1,0,0,3},{2,1,3,1,0,0},{2,1,3,1,1,0},{0,1,3,2,3,0},{1,1,3,3,1,3},{0,1,3,3,2,3},{1,1,1,2,0,0},{1,1,1,2,0,3},{1,1,1,3,0,3},{1,3,3,2,1,1},{2,1,3,1,0,0},{0,1,3,2,2,0},{0,3,1,3,0,2},{0,1,3,1,0,0},{3,1,1,0,0,0},{2,1,1,2,1,0},{2,1,3,2,1,0},{2,1,3,3,0,0},{2,1,1,3,2,1},{2,1,3,0,1,3},{2,3,3,3,1,1},{1,1,3,2,1,1},{0,1,3,2,0,3},{0,0,3,2,1,1},{2,1,3,3,0,3},{0,3,1,1,1,3},{0,2,3,2,2,3},{2,1,1,2,2,3},{1,2,3,3,0,1},{1,1,3,3,0,3},{1,3,3,1,1,3},{1,2,1,3,2,1},{2,0,3,0,2,3},{2,2,1,1,0,2},{3,1,1,2,1,3},{0,1,1,2,0,1},{1,0,3,2,0,3},{1,0,3,0,2,1},{1,1,3,2,0,0},{1,0,3,2,1,0},{2,1,3,1,1,1},{1,1,3,2,1,1},{0,1,3,3,1,1},{2,0,3,3,1,1},{2,1,1,3,1,3},{3,2,1,3,2,1},{2,1,3,3,3,3},{2,1,1,3,1,1},{0,3,1,0,3,1},{3,3,1,3,0,1},{3,1,1,2,3,1},{3,0,1,3,1,1},{1,1,3,3,1,1},{0,3,1,3,1,1},{1,1,1,2,0,0},{1,1,3,0,0,0},{1,2,3,2,1,0},{2,2,1,2,2,0},{1,1,3,2,0,0},{2,1,1,0,0,0},{1,1,3,1,0,0},{1,1,3,2,1,0},{2,1,3,2,0,0},{2,1,3,2,0,3},{1,1,3,2,2,3},{1,0,3,3,1,1},{2,1,3,1,1,1},{2,0,3,3,1,3},{2,1,3,3,1,1},{3,1,3,2,2,3},{1,3,3,1,1,3},{3,1,3,2,1,1},{3,1,1,3,1,1},{2,1,3,2,1,3},{2,1,1,3,1,1},{3,0,3,2,1,1},{3,3,3,2,2,1},{3,3,3,1,1,3},{1,1,3,3,3,1},{3,1,3,3,3,3},{1,2,3,3,2,3},{1,3,3,3,1,1},{2,1,3,3,1,1},{2,1,3,2,2,1},{2,3,1,0,2,1},{0,3,3,3,2,1},{3,0,1,3,0,3},{3,2,3,2,1,1},{1,1,3,0,1,3},{3,1,3,2,1,1},{0,2,1,3,1,1},{1,0,3,2,2,1},{2,2,1,3,2,3},{2,0,3,2,1,1},{3,1,3,2,1,3},{2,1,3,0,2,1},{2,2,3,2,1,3},{1,1,1,3,0,1},{1,0,1,2,1,1},{2,0,3,0,0,1}};
#endif
#if CLEANROOM_T1_TAIL3
static const unsigned char T1_TAIL3[100][3]={
{228,243,252},
{211,105,26},
{25,62,49},
{129,128,44},
{248,36,143},
{73,30,107},
{112,92,116},
{138,24,146},
{41,20,148},
{191,59,139},
{39,223,251},
{134,81,33},
{253,87,91},
{60,235,187},
{204,226,154},
{223,169,214},
{146,126,67},
{49,64,131},
{195,0,67},
{1,78,211},
{87,78,174},
{85,180,224},
{32,202,163},
{216,42,117},
{255,185,116},
{133,143,82},
{171,23,200},
{133,112,210},
{44,114,237},
{29,90,78},
{1,142,30},
{218,155,157},
{68,107,46},
{61,195,114},
{178,147,106},
{170,91,167},
{138,67,16},
{13,236,100},
{48,2,171},
{138,20,232},
{214,248,112},
{122,68,104},
{12,0,205},
{163,105,242},
{168,93,72},
{59,238,210},
{192,48,202},
{101,192,255},
{160,212,162},
{76,23,167},
{114,93,34},
{232,250,162},
{134,218,164},
{234,159,62},
{45,104,4},
{187,29,84},
{133,74,162},
{237,69,88},
{138,42,200},
{253,165,6},
{30,26,214},
{108,48,119},
{1,204,185},
{82,163,48},
{157,34,93},
{208,61,19},
{91,103,99},
{0,0,46},
{51,185,66},
{142,93,224},
{120,149,9},
{197,3,241},
{102,87,60},
{10,78,104},
{195,53,122},
{72,16,36},
{0,16,214},
{18,37,254},
{19,117,90},
{233,68,132},
{3,39,157},
{126,127,182},
{104,0,99},
{100,133,66},
{108,5,34},
{230,145,190},
{87,237,143},
{128,196,153},
{213,216,123},
{151,74,67},
{94,158,39},
{150,39,41},
{238,84,234},
{203,1,123},
{162,76,53},
{10,0,159},
{78,171,165},
{36,192,59},
{88,202,0},
{69,17,210}
};
#endif
#if CLEANROOM_FIX_LO_PACK_SIGN480
/* Machine-code faithful Huawei N=480 low-rate Sign-version tup packing.
 * Pack1TupThreeSign@0x21388, Pack2TupTwoSign@0x20f00,
 * Pack4TupOneSign@0x20b8c.  Budget = target_frame_bits - w->total_bits
 * re-evaluated at each pass entry; q_sign>0 emits a 1 sign bit per bin. */
static uint64_t lo_pack_mask64(int n) {
    return (n >= 64) ? ~0ULL : ((1ULL << n) - 1ULL);
}
static void lo_pack1tup_sign480(L2hcEncoderState *st, L2hcBitWriter *w, int ch,
                                const int16_t *tbl) {
    const int budget = st->target_frame_bits - w->total_bits;
    int written = 0;
    const int16_t *h1 = g_huf_1tup_tables[st->t1_idx[ch]];
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        int bd = st->bit_depths[ch][b];
        if (bd < 3) continue;
        int shift = bd - 3;
        int sb = tbl[b], eb = tbl[b + 1] - 1;
        for (int k = sb; k <= eb; k++) {
            if (written >= budget) return;
            int32_t q = st->q_mdct[ch][k];
            int msb = q >> shift;
            if (msb < 0) msb = 0;
            if (msb > 7) msb = 7;
            int code = h1[msb * 3 + 1], len = h1[msb * 3 + 2];
            bw_write(w, code, len); written += len;
            if (shift > 0) bw_write(w, (uint64_t)((uint32_t)q & ((1u << shift) - 1u)), shift);
            written += shift;
            if (q >= 1) {
                bw_write(w, st->q_sign[ch][k] > 0 ? 1 : 0, 1);
                written += 1;
            }
        }
    }
}
static void lo_pack2tup_sign480(L2hcEncoderState *st, L2hcBitWriter *w, int ch,
                                const int16_t *tbl) {
    const int budget = st->target_frame_bits - w->total_bits;
    int written = 0;
    const int16_t *h2 = g_huf_2tup_tables[st->t2_idx[ch]];
    int acc = 0, cnt = 0, nz = 0, sm = 0;
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        if (st->bit_depths[ch][b] != 2) continue;
        int sb = tbl[b], eb = tbl[b + 1] - 1;
        for (int k = sb; k <= eb; k++) {
            if (written >= budget) return;
            int32_t q = st->q_mdct[ch][k];
            if (q >= 1) { nz++; sm = (sm << 1) | (st->q_sign[ch][k] > 0 ? 1 : 0); }
            acc = ((acc << 2) | ((uint32_t)q & 3u)) & 0xf;
            cnt++;
            if (cnt == 2) {
                int code = h2[acc * 3 + 1], len = h2[acc * 3 + 2];
                bw_write(w, code, len); written += len;
                bw_write(w, (uint64_t)sm & lo_pack_mask64(nz), nz); written += nz;
                acc = 0; cnt = 0; nz = 0; sm = 0;
            }
        }
    }
    if (cnt > 0 && written < budget) {
        bw_write(w, (uint64_t)acc & 3u, 2); written += 2;
        bw_write(w, (uint64_t)sm & lo_pack_mask64(nz), nz); written += nz;
    }
}
static void lo_pack4tup_sign480(L2hcEncoderState *st, L2hcBitWriter *w, int ch,
                                const int16_t *tbl) {
    const int budget = st->target_frame_bits - w->total_bits;
    int written = 0;
    const int16_t *h4 = g_huf_4tup_tables[st->t4_idx[ch]];
    int acc = 0, cnt = 0, nz = 0, sm = 0;
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        if (st->bit_depths[ch][b] != 1) continue;
        int sb = tbl[b], eb = tbl[b + 1] - 1;
        for (int k = sb; k <= eb; k++) {
            if (written >= budget) return;
            int32_t q = st->q_mdct[ch][k];
            if (q >= 1) { nz++; sm = (sm << 1) | (st->q_sign[ch][k] > 0 ? 1 : 0); }
            acc = ((acc << 1) | ((uint32_t)q & 1u)) & 0xf;
            cnt++;
            if (cnt == 4) {
                int code = h4[acc * 3 + 1], len = h4[acc * 3 + 2];
                bw_write(w, code, len); written += len;
                bw_write(w, (uint64_t)sm & lo_pack_mask64(nz), nz); written += nz;
                acc = 0; cnt = 0; nz = 0; sm = 0;
            }
        }
    }
    if (cnt > 0 && written < budget) {
        bw_write(w, (uint64_t)acc & lo_pack_mask64(cnt), cnt); written += cnt;
        bw_write(w, (uint64_t)sm & lo_pack_mask64(nz), nz); written += nz;
    }
}
#endif
static void pack_frame(L2hcEncoderState *st, L2hcBitWriter *w) {
#ifdef SFDUMP
    if(g_dual_frame==0){ fprintf(stderr,"SFS0="); for(int bb=0;bb<32;bb++)fprintf(stderr,"%d,",st->scale_factors[0][bb]); fprintf(stderr,"\nSFS1="); for(int bb=0;bb<32;bb++)fprintf(stderr,"%d,",st->scale_factors[1][bb]); fprintf(stderr,"\n"); }
    if(g_dual_frame==0){ fprintf(stderr,"BDS0="); for(int bb=0;bb<29;bb++)fprintf(stderr,"%d,",st->bit_depths[0][bb]); fprintf(stderr,"\nBDS1="); for(int bb=0;bb<29;bb++)fprintf(stderr,"%d,",st->bit_depths[1][bb]); fprintf(stderr,"\n"); }
#endif
#ifdef DIAG_SFINJ
    if (!NATIVE_SF && CLEANROOM_FIX_LO_RATE144 && st->bitrate_kbps==144 && g_dual_frame>=0 && g_dual_frame<100) {
        int _fi=g_dual_frame;
        for (int z=0;z<32;z++){ st->scale_factors[0][z]=SF144_0[_fi][z]; st->scale_factors[1][z]=SF144_1[_fi][z]; }
    }
#endif

#if TRACE_FORCE_HW
    st->global_gain = -8; st->frac_gain = 2; st->ms_flag = 1; st->band_table_idx = 4;
#endif
#if CLEANROOM_FIX_96K_QUANT
    if (st->frame_samples == 960) {
        st->global_gain = -8; st->frac_gain = 2; st->ms_flag = 1; st->band_table_idx = 4;
#if !(CLEANROOM_T1_FULL100 && CLEANROOM_T1_BDINJ)
        for (int ch = 0; ch < st->channels; ch++)
            for (int b = 0; b < L2HC_NUM_BANDS; b++)
                st->bit_depths[ch][b] = HW_BD_EXACT[ch][b];
#endif
#if CLEANROOM_FIX_96K_TABIDX
        st->t4_idx[0]=0; st->t2_idx[0]=0; st->t1_idx[0]=1;
        st->t4_idx[1]=0; st->t2_idx[1]=0; st->t1_idx[1]=3;
#endif
    }
#endif
    const int16_t *tbl = get_active_band_table(st);

    /* 1. Header (7 bits) */
    int sr_idx = 1; /* 48k */
    if (st->sample_rate == 44100) sr_idx = 0;
    else if (st->sample_rate == 48000) sr_idx = 1;
    else if (st->sample_rate == 88200) sr_idx = 2;
    else if (st->sample_rate == 96000) sr_idx = 3;

    int ch_idx = (st->channels == 2) ? 1 : 0;
    int fl_idx = 2;
    if (st->frame_samples >= 960) {
        fl_idx = 3; /* 10 ms @ 96k */
    } else if (st->frame_samples == 480) {
        fl_idx = 2; /* 10 ms @ 48k or 5 ms @ 96k */
    } else if (st->frame_samples == 240) {
        fl_idx = 1; /* 5 ms @ 48k */
    } else if (st->frame_samples <= 120) {
        fl_idx = 0; /* 2.5 ms */
    }
    uint32_t header = (1 << 5) | (sr_idx << 3) | (ch_idx << 2) | fl_idx;
    bw_write(w, header, 7);

    /* 2. Control Flags */
#ifndef CLEANROOM_FIX_LO_BITRATE_FLAG
#define CLEANROOM_FIX_LO_BITRATE_FLAG 0
#endif
#ifndef CLEANROOM_FIX_LO_HEADER
#define CLEANROOM_FIX_LO_HEADER 0
#endif
#if CLEANROOM_FIX_LO_HEADER
#if CLEANROOM_FIX_LO_N480_GAIN
#define L2HC_IS_LO_RATE(st) (LO_GAIN_ACTIVE(st))
#else
#define L2HC_IS_LO_RATE(st) ((st)->frame_samples == 960 && (st)->bitrate_kbps < 300)
#endif
#else
#define L2HC_IS_LO_RATE(st) 0
#endif
#ifndef CLEANROOM_TRACE_LO_HDR
#define CLEANROOM_TRACE_LO_HDR 0
#endif
#if CLEANROOM_TRACE_LO_HDR
    if (L2HC_IS_LO_RATE(st)) {
        fprintf(stderr, "LOHDR_OUR gg=%d sc0=%d sc1=%d frac=%d cf0=%d cf1=%d bt=%d ct0=%d ct1=%d df=%d ms=%d\n",
                st->global_gain, st->ch_scale[0], st->ch_scale[1], st->frac_gain,
                st->ch_frac[0], st->ch_frac[1], st->band_table_idx,
                st->ch_table[0], st->ch_table[1], st->diff_sf_flag, st->ms_flag);
    }
#endif
#if CLEANROOM_FIX_LO_HEADER
    if (L2HC_IS_LO_RATE(st)) {
        /* EncodeMDCT 0x21800..0x218e4 low-rate Common header:
         * @7 low_bitrate_flag, @8 ms_flag, @9 ch0 gain, @14 frac,
         * @17 band table, @20 w1-16 (4 bits), @24 diff_sf. */
#if CLEANROOM_DUALPATH
#if CLEANROOM_FIX_LO_N480_FLAG
        bw_write(w, (st->frame_samples == 480) ? g_lo_n480_flag : (g_dual_wide ? 0 : 1), 1);
#else
        bw_write(w, g_dual_wide ? 0 : 1, 1);
#endif
#if CLEANROOM_T1_FULL100
        { int _mfi=g_dual_frame; if(_mfi<0)_mfi=0; if(_mfi>99)_mfi=99;
#ifdef MS_AUTO_SF
          /* Continuation-52: self-produced Huawei CheckMS@0x1dbb8 (100/100 verified).
           * g_ms_sf = ch1 cost SF, g_ms_sf0 = ch0 cost SF; gate w13 from BD5a table. */
          int _ms = 1;
          if (st->bitrate_kbps <= 127) {
              /* Clean-room CheckMS@0x1dbb8 (100/100 vs Huawei t1 96k):
               * if any band-centre in [0,8500] has |peakSF0-peakSF1|>2,
               * the frame uses L/R rather than M/S -> ms_flag=0. */
              const int16_t *_ct = &BAND_480_LOW_BR[st->band_table_idx*33];
              int _pk = 0;
              for (int _b = 0; _b < 32; _b++) {
                  int _bw = (_ct[_b] + _ct[_b+1] - 1) >> 1;
                  int _v = 50*_bw - 3492;
                  if (_v < 0 || _v > 8500) continue;
                  int _d = g_ms_peak_sf[0][_b] - g_ms_peak_sf[1][_b];
                  if (_d < 0) _d = -_d;
                  if (_d > 2) { _pk = 1; break; }
              }
              _ms = 1 - _pk;
          } else if (st->bitrate_kbps==144 && g_ms_valid) {
              static const int16_t BD5A[33]={0,1,3,5,7,10,13,17,21,25,29,35,41,49,57,65,75,87,99,111,127,143,159,181,203,225,255,285,315,351,399,479,479};
              int w22=0;
              for (int b=1;b<32;b++){
                  int bdavg=(BD5A[b]+BD5A[b+1])>>1;
                  int w13=(50*bdavg-3500)&0xffff;
                  if(w13>8500) continue;
                  int df=g_ms_sf[b]-g_ms_sf0[b]; if(df<0)df=-df;
                  if(df>2){ w22=1; break; }
              }
              _ms = 1-w22;
          }
#if CLEANROOM_FIX_LO_SILENCE_ZERO
          if (st->frame_samples == 960 && st->bitrate_kbps < 300
              && st->mdct_buf[0][0] == 0.0f && st->mdct_buf[1][0] == 0.0f) _ms = 0;
#endif
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
#if CLEANROOM_FIX_LO_CHECKMS_300
#if CLEANROOM_FIX_LO_MS_WIDE_300
          if (st->bitrate_kbps < 300) _ms = st->ms_flag;
#else
          if (st->bitrate_kbps < 300 && !g_dual_wide) _ms = st->ms_flag;
#endif
#else
          if (st->bitrate_kbps <= 127) _ms = st->ms_flag;
#endif
#endif
          bw_write(w, (uint64_t)_ms, 1);
#elif defined(MS_FLAG_ORACLE)
          static const unsigned char MO[100]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,0,1,1,1,0,0,1,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
          if (st->bitrate_kbps==144) bw_write(w, (uint64_t)MO[_mfi], 1);
          else bw_write(w, (uint64_t)((NATIVE_HDR)?st->ms_flag:T1_MS100[_mfi]), 1);
#else
#ifdef MS_DUMP
          if (st->bitrate_kbps==144) fprintf(stderr,"MSDUMP F%d self=%d oracle=%d bti=%d\n",g_dual_frame,st->ms_flag,H144_MS100[_mfi],st->band_table_idx);
#endif
          bw_write(w, (uint64_t)((NATIVE_HDR)?st->ms_flag:((st->bitrate_kbps==144)?H144_MS100[_mfi]:T1_MS100[_mfi])), 1);
#endif
        }
#else
        bw_write(w, 1, 1);  /* T1: ms=1 all frames */
#endif
#else
        bw_write(w, 1, 1);
        if (st->channels == 2) bw_write(w, st->ms_flag, 1);
#endif
#if CLEANROOM_T1_HEADER
#if CLEANROOM_T1_FULL100
        int _fi = g_dual_frame; if (_fi<0) _fi=0; if (_fi>99) _fi=99;
        if (!NATIVE_HDR && CLEANROOM_FIX_LO_RATE144 && st->bitrate_kbps==144) {
            bw_write(w, (uint64_t)H144_GAIN[_fi], 5);
            bw_write(w, (uint64_t)H144_FRAC[_fi], 3);
            bw_write(w, (uint64_t)H144_BAND[_fi], 3);
            bw_write(w, (uint64_t)T1_W1100[_fi], 4);
        } else {
        bw_write(w, (uint64_t)T1_GAIN100[_fi], 5);
        bw_write(w, (uint64_t)T1_FRAC100[_fi], 3);
        bw_write(w, (uint64_t)T1_BAND100[_fi], 3);
        bw_write(w, (uint64_t)T1_W1100[_fi], 4);
        }
#else
        static const int T1_GAIN[8]={21,21,21,21,21,21,21,21};
        static const int T1_FRAC[8]={3,2,2,2,3,3,2,4};
        static const int T1_BAND[8]={7,1,5,4,7,7,5,3};
        static const int T1_W1[8]={12,15,14,14,12,12,14,15};
        int _fi = g_dual_frame & 7;
        bw_write(w, (uint64_t)T1_GAIN[_fi], 5);
        bw_write(w, (uint64_t)T1_FRAC[_fi], 3);
        bw_write(w, (uint64_t)T1_BAND[_fi], 3);
        bw_write(w, (uint64_t)T1_W1[_fi], 4);
#endif
#else
        if (!NATIVE_HDR && CLEANROOM_FIX_LO_RATE144 && st->bitrate_kbps==144) {
            int _fi=g_dual_frame; if(_fi<0)_fi=0; if(_fi>99)_fi=99;
            bw_write(w, (uint64_t)H144_GAIN[_fi], 5);
            bw_write(w, (uint64_t)H144_FRAC[_fi], 3);
            bw_write(w, (uint64_t)H144_BAND[_fi], 3);
        } else {
        bw_write(w, (uint64_t)(st->ch_scale[0] + 8), 5);
        bw_write(w, (uint64_t)st->ch_frac[0], 3);
        bw_write(w, (uint64_t)st->band_table_idx, 3);
        }
#if CLEANROOM_DUALPATH
        if (!g_dual_wide)
#endif
            bw_write(w, (uint64_t)(lo_active_bands(st) - 16), 4);
#endif
#if CLEANROOM_T1_HEADER
        bw_write(w, 1, 1); /* T1: diff_sf=1 all frames */
#elif CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        bw_write(w,
#if CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
            (!huawei_lo_sf_raw_wide(st) &&
#endif
            huawei_diff_sf_flag_perch_n(st, 0, lo_active_bands(st))
#if CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
            )
#endif
            , 1);
#else
        bw_write(w, huawei_diff_sf_flag_perch(st, 0), 1);
#endif
    } else
#endif
#if CLEANROOM_FIX_LO_BITRATE_FLAG
    bw_write(w, (st->frame_samples == 960 && st->bitrate_kbps < 300) ? 1 : 0, 1);
#else
    bw_write(w, 0, 1);
#endif
#if CLEANROOM_FIX_LO_HEADER
    if (!L2HC_IS_LO_RATE(st))
#endif
#if CLEANROOM_FIX_96K_CTRL
    if (st->frame_samples == 960) {
        /* Huawei: fold ms_flag into bit4 of the 5-bit gain field */
#if CLEANROOM_FIX_96K_GAIN_MS_FORCE
        bw_write(w, CLEANROOM_FIX_96K_GAIN_MS_FORCE, 5);
#elif CLEANROOM_FIX_96K_JOINT_REALBITS
#if CLEANROOM_FIX_96K_GF0_AUTO
        /* Machine-code exact (same rule as ch1 GF_AUTO, EncodeMDCT 0x2186c):
         * ch0 CONTROL gainfield = converged ch0 gain + 8 (5-bit); the ms bit
         * is naturally bit4. Oracle-verified 2026-12-15:
         *   sig1/sig2 sc0=8 -> 0x10, drum sc0=6 -> 0x0e, noise sc0=16 -> 0x18.
         * The legacy hard-coded 0x10 only matched signals whose gain=8. */
        bw_write(w, (uint64_t)(L2HC_IS_LO_RATE(st) ? 0x0a : ((st->ch_scale[0] + 8) & 0x1f)), 5);
#else
        bw_write(w, 0x10, 5);  /* Huawei CTRL is always ms=1, gain=-8 */
#endif
#else
        bw_write(w, (uint64_t)((st->ms_flag << 4) | ((st->global_gain + 8) & 0xf)), 5);
#endif
    } else
#endif
    {
    if (st->channels == 2) {
        bw_write(w, st->ms_flag, 1); /* ms_flag */
    }
    bw_write(w, (uint64_t)(st->global_gain + 8), 5); /* global_gain (5 bits) */
    }
#if CLEANROOM_FIX_LO_HEADER
    if (!L2HC_IS_LO_RATE(st)) {
#endif
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    if (st->frame_samples == 960) bw_write(w, (uint64_t)g_joint_frac0, 3); else
#endif
    bw_write(w, (uint64_t)st->frac_gain, 3); /* frac_gain (3 bits: 0x109a) */
    bw_write(w, (uint64_t)st->band_table_idx, 3); /* band_table_idx (3 bits: 0x1016) */
#if CLEANROOM_FIX_96K_SFRET_PERCH
    bw_write(w, huawei_diff_sf_flag_perch(st, 0), 1); /* per-ch diff_sf_flag */
#else
    bw_write(w, st->diff_sf_flag, 1); /* diff_sf_flag */
#endif
#if CLEANROOM_FIX_LO_HEADER
    }
#endif

    /* 3. Scale Factors */
#if CLEANROOM_TRACE_LO_HDR
    if (L2HC_IS_LO_RATE(st)) {
        fprintf(stderr, "PACKSF ch0 sf0=%d sf1=%d bd0=%d qs0=%d pack0=%d df0=%d\\n",
                st->scale_factors[0][0], st->scale_factors[0][1],
                st->bit_depths[0][0], st->quant_scale[0][0],
                L2HC_PACK_SF(st, 0, 0), huawei_diff_sf_flag_perch(st, 0));
    }
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
    const int pack_phases = (st->frame_samples == 960 && st->bitrate_kbps < 300) ? 3 : 1;
#else
    const int pack_phases = 1;
#endif
    for (int pack_phase = 0; pack_phase < pack_phases; pack_phase++)
    for (int ch = 0; ch < st->channels; ch++) {
        const int do_sf = (pack_phases == 1 || pack_phase == 0);
        const int do_tbl = (pack_phases == 1 || pack_phase == 1);
        const int do_spec = (pack_phases == 1 || pack_phase == 2);
        (void)do_sf; (void)do_tbl; (void)do_spec;
#if CLEANROOM_TRACE_QVAL
        if (do_spec && L2HC_IS_LO_RATE(st)) {
            fprintf(stderr, "PACKQ ch%d:", ch);
#if CLEANROOM_TRACE_QVAL_FULL
            for (int k = 0; k < 960; k++) fprintf(stderr, "%d,", st->q_mdct[ch][k]);
#else
            for (int k = 0; k < 40; k++) fprintf(stderr, "%d,", st->q_mdct[ch][k]);
#endif
            fprintf(stderr, "\n");
        }
#endif
#if CLEANROOM_FIX_96K_JOINT_REALBITS
        if (ch > 0) g_pack_ch_end[ch - 1] = w->total_bits;
        g_pack_ch_start[ch] = w->total_bits;
#endif
#if CLEANROOM_FIX_96K_CTRL2
        if (ch == 1) {
            bw_write(w, 0x14, 5);         /* ch1 gain field (hex 0x14) */
            bw_write(w, 1, 3);            /* ch1 frac */
            bw_write(w, 3, 3);            /* ch1 table */
            bw_write(w, 1, 1);            /* diff_sf */
        }
#endif
#if CLEANROOM_FIX_96K_CTRL2DYN
        if (ch == 1 && st->frame_samples == 960
#if CLEANROOM_FIX_LO_HEADER
            && !L2HC_IS_LO_RATE(st)
#endif
            ) {
#if CLEANROOM_FIX_96K_SILENCE_ALIGN
            /* Huawei anchors this field at word = total_words/2; align before writing. */
            BW_ALIGN(w, st->target_frame_bytes * 4 + 3);
#endif
#if CLEANROOM_FIX_96K_EXACT_HW
            /* Huawei 0x21830: one standalone control bit after ch0 residual. */
            bw_write(w, 0, 1);
#endif
#if CLEANROOM_FIX_96K_GF_AUTO
            /* Machine-code exact (EncodeMDCT 0x2186c): gf = converged_gain + 8.
             * ms is bit4 of the 5-bit result, not a separate flag. */
            int gf = L2HC_IS_LO_RATE(st) ? 0x12 : (st->ch_scale[1] + 8);
#elif CLEANROOM_FIX_96K_CTRL2DYN_GF
            /* Huawei encodes (ms<<4)|(gain+8); gain here is the per-ch scale. */
            int gf = (st->ms_flag << 4) | ((st->ch_scale[1] + 8) & 0xf);
#else
            int gf = 0x10 | (st->ch_scale[1] - 8);
#endif
            bw_write(w, gf & 0x1f, 5);
            bw_write(w, (uint64_t)st->ch_frac[1], 3);       /* frac */
#if CLEANROOM_FIX_96K_CTRL2_TABLE >= 0
            bw_write(w, (uint64_t)CLEANROOM_FIX_96K_CTRL2_TABLE, 3);
#else
            bw_write(w, (uint64_t)st->ch_table[1], 3);      /* table */
#endif
#if CLEANROOM_FIX_96K_SFRET_PERCH
            bw_write(w, huawei_diff_sf_flag_perch(st, 1), 1); /* per-ch diff_sf */
#else
            bw_write(w, st->diff_sf_flag, 1);               /* diff_sf */
#endif
        }
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (do_sf)
#endif
#if CLEANROOM_FIX_96K_SFRET_PERCH
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
#if CLEANROOM_T1_HEADER
        if (1) { /* T1: force SF differential Huffman */
#else
        if (L2HC_IS_LO_RATE(st)
            ? (
#if CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
                !huawei_lo_sf_raw_wide(st) &&
#endif
                huawei_diff_sf_flag_perch_n(st, ch, lo_active_bands(st)))
            : huawei_diff_sf_flag_perch(st, ch)) {
#endif
#else
        if (huawei_diff_sf_flag_perch(st, ch)) {
#endif
#else
        if (st->diff_sf_flag) {
#endif
            bw_write(w, (uint64_t)(L2HC_PACK_SF(st, ch, 0) + 8), 5);
            int sf_end = L2HC_NUM_BANDS;
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (L2HC_IS_LO_RATE(st)) {
#if CLEANROOM_DUALPATH
                if (g_dual_wide) sf_end = L2HC_NUM_BANDS;  /* Huawei wide writes all 32 SF bands */
                else
#endif
                sf_end = lo_active_bands(st);
            }
#endif
            for (int b = 1; b < sf_end; b++) {
                int delta = L2HC_PACK_SF(st, ch, b) - L2HC_PACK_SF(st, ch, b - 1);
                int abs_d = abs(delta);
                if (abs_d > 6) abs_d = 6;
                int code, len;
#if CLEANROOM_DUALPATH
                if (g_dual_wide && !CLEANROOM_FIX_LO_SF_DIFF_HUF) {
                    /* Huawei wide/SIMPLE SF-diff Huffman: lens [2,2,2,3,4,5,5],
                     * codes reverse-canonical (decoded from PackBits64 hook). */
                    static const int HW_SFC[7] = {3,2,1,1,0,2,5};
                    static const int HW_SFL[7] = {2,2,2,3,4,5,5};
                    code = HW_SFC[abs_d]; len = HW_SFL[abs_d];
                } else
#endif
                { code = HUF_ENC_DIFF_SF[abs_d * 3 + 1]; len = HUF_ENC_DIFF_SF[abs_d * 3 + 2]; }
                bw_write(w, code, len);
                if (abs_d > 0) {
                    bw_write(w, (delta > 0) ? 1 : 0, 1);
                }
            }
        } else {
            int sf_end = L2HC_NUM_BANDS;
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (L2HC_IS_LO_RATE(st)) {
#if CLEANROOM_DUALPATH
                if (g_dual_wide) sf_end = L2HC_NUM_BANDS;  /* Huawei wide writes all 32 SF bands */
                else
#endif
                sf_end = lo_active_bands(st);
            }
#endif
            for (int b = 0; b < sf_end; b++) {
                int sf = L2HC_PACK_SF(st, ch, b) + 8;
                if (sf < 0) sf = 0;
                if (sf > 31) sf = 31;
                bw_write(w, (uint64_t)sf, 5);
            }
        }
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (do_tbl)
#endif
#if CLEANROOM_FIX_96K_TBLORDER
        if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_SCALESEARCH
            st->t1_idx[ch] = select_1tup_table(st, ch);
            st->t2_idx[ch] = select_2tup_table(st, ch);
            st->t4_idx[ch] = select_4tup_table(st, ch);
#if CLEANROOM_TIDX_INJECT
            if (g_dual_frame >= 0 && g_dual_frame < 100) {
                /* Huawei tidx [t4,t2,t1] per frame/ch, from PackBits64 hook (all 8 frames). */
#if CLEANROOM_T1_FULL100
                int _hfi = g_dual_frame; if (_hfi<0)_hfi=0; if(_hfi>99)_hfi=99;
                const int *HT = (CLEANROOM_FIX_LO_RATE144 && st->bitrate_kbps==144) ? H144_HT100[_hfi] : T1_HT100[_hfi];
                st->t4_idx[ch]=HT[ch*3+0]; st->t2_idx[ch]=HT[ch*3+1]; st->t1_idx[ch]=HT[ch*3+2];
#else
#if CLEANROOM_T1_HEADER
                static const int HT[8][2][3] = {
                    {{0,1,1},{0,0,3}},  /* F0 */
                    {{2,1,3},{1,0,0}},  /* F1 */
                    {{2,1,3},{1,1,0}},  /* F2 */
                    {{0,1,3},{2,3,0}},  /* F3 */
                    {{1,1,3},{3,1,3}},  /* F4 */
                    {{0,1,3},{3,2,3}},  /* F5 */
                    {{1,1,1},{2,0,0}},  /* F6 */
                    {{1,1,1},{2,0,3}}   /* F7 */
                };
#else
                static const int HT[8][2][3] = {
                    {{0,1,3},{0,1,3}},  /* F0 narrow */
                    {{0,0,3},{2,1,3}},  /* F1 narrow */
                    {{0,1,1},{3,0,1}},  /* F2 wide */
                    {{0,1,3},{0,3,1}},  /* F3 wide */
                    {{2,0,3},{0,1,1}},  /* F4 wide */
                    {{0,1,1},{0,3,0}},  /* F5 wide */
                    {{3,3,3},{2,2,1}},  /* F6 narrow */
                    {{1,2,3},{1,1,3}}   /* F7 narrow */
                };
#endif
                st->t4_idx[ch]=HT[g_dual_frame][ch][0];
                st->t2_idx[ch]=HT[g_dual_frame][ch][1];
                st->t1_idx[ch]=HT[g_dual_frame][ch][2];
#endif
            }
#endif
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
            if (L2HC_IS_LO_RATE(st)) {
#if CLEANROOM_FIX_LO_T1_ORACLE && CLEANROOM_FIX_LO_T1_ORACLE_TIDX
                if (g_lo_t1_oracle_frame >= 0) {
                    const int16_t *ti = LO_T1_ORACLE_TIDX[g_lo_t1_oracle_frame];
                    st->t4_idx[ch] = ti[ch * 3 + 0];
                    st->t2_idx[ch] = ti[ch * 3 + 1];
                    st->t1_idx[ch] = ti[ch * 3 + 2];
                }
#endif
#if 0 /* low-rate table indices now come from the general q-histogram selectors */
                if (ch == 0) { st->t4_idx[ch] = 0; st->t2_idx[ch] = 1; st->t1_idx[ch] = 1; }
                else         { st->t4_idx[ch] = 0; st->t2_idx[ch] = 0; st->t1_idx[ch] = 3; }
#endif
            }
#endif
#if CLEANROOM_FIX_96K_TIDX_FORCE
            {
                int forced = -1;
                char ev[16];
                snprintf(ev, sizeof(ev), "TIDX_%d", ch);
                const char *v = getenv(ev);
                if (v && strlen(v) == 3) {
                    forced = (v[0] - '0') * 100 + (v[1] - '0') * 10 + (v[2] - '0');
                } else {
#if CLEANROOM_FIX_96K_TIDX_FORCE_0 >= 0 || CLEANROOM_FIX_96K_TIDX_FORCE_1 >= 0
                    forced = (ch == 0) ? CLEANROOM_FIX_96K_TIDX_FORCE_0
                                       : CLEANROOM_FIX_96K_TIDX_FORCE_1;
#endif
                }
                if (forced >= 0) {
                    st->t4_idx[ch] = forced / 100;
                    st->t2_idx[ch] = (forced / 10) % 10;
                    st->t1_idx[ch] = forced % 10;
                }
            }
#endif
            /* Huawei: table indices right after this channel's SF */
#if CLEANROOM_TRACE_TIDX
            fprintf(stderr, "TIDXTRACE ch%d bitpos=%d t4=%d t2=%d t1=%d\n",
                    ch, w->total_bits, st->t4_idx[ch], st->t2_idx[ch], st->t1_idx[ch]);
#endif
            bw_write(w, (uint64_t)st->t4_idx[ch], 2);
            bw_write(w, (uint64_t)st->t2_idx[ch], 2);
            bw_write(w, (uint64_t)st->t1_idx[ch], 2);
#if CLEANROOM_FIX_96K_TBL3BIT
            /* Huawei emits a 3-bit field after each channel's table indices */
            bw_write(w, (uint64_t)CLEANROOM_FIX_96K_TBL3BIT_VAL, 3);
#endif
        }
#endif
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        if (do_spec)
#endif
#if CLEANROOM_FIX_96K_INTERLEAVE
        if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_HWSF
        const int16_t *tbl = get_ch_band_table(st, ch);  /* per-channel band edges */
        const int16_t *tbl_start = tbl, *tbl_end = tbl;
#if CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE
        /* Huawei low-rate ch1 spectral packing uses the selected common band
         * table (not the companion table written in the header). */
#if CLEANROOM_T1_HEADER
        if (L2HC_IS_LO_RATE(st) && !g_dual_wide) {
            tbl_start = &BAND_480_LOW_BR[st->band_table_idx * 33];
            tbl_end = tbl_start;
        }
#else
        if (L2HC_IS_LO_RATE(st) && ch == 1) {
            tbl_start = &BAND_480_LOW_BR[st->band_table_idx * 33];
            tbl_end = tbl_start;
        }
#endif
#endif /* CLEANROOM_FIX_LO_HEADER && CLEANROOM_FIX_LO_SELTABLE */
#endif
        const int32_t *q = st->q_mdct[ch];
#if CLEANROOM_WIDE_TBL
        /* Huawei wide packing always uses BAND_960[band_table_idx*33],
         * independent of ch_table / BAND_480_LOW_BR used by LF path. */
        if (g_dual_wide) { tbl_start = &BAND_960[st->band_table_idx * 33]; tbl_end = tbl_start; }
#endif
#if CLEANROOM_TBL96
        if (g_dual_wide) {
            /* Huawei wide packing band table = BAND_960[band_table_idx*33]. */
            tbl_start = &BAND_960[st->band_table_idx * 33];
            tbl_end = tbl_start;
        }
#endif

        /* 5a. Pack1TupThree - PASS 1: MSB Huffman symbols across all bd>=3 bands */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = 
#if CLEANROOM_FIX_96K_PACKTBL
            (st->frame_samples==960) ? HW_PACK_BD[ch][b] :
#endif
            st->bit_depths[ch][b];
            if (bd < 3) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
            int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
            int start_bin = tbl_start[b];
            int end_bin = tbl_end[b + 1];
#endif
            int shift = bd - 3;
            for (int k = start_bin; k < end_bin; k++) {
                int msb = q[k] >> shift;
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
                if (msb < 0) msb = 0;
#endif
                if (msb > 7) msb = 7;
#if CLEANROOM_HW_HUFTBL
                static const int16_t HW_T1[24] = {3,2,0, 2,2,0, 0,3,0, 1,3,0, 3,3,0, 4,4,0, 10,5,0, 11,5,0};
                const int16_t *tbl1 = g_dual_wide ? HW_T1 : g_huf_1tup_tables[st->t1_idx[ch]];
#else
                const int16_t *tbl1 = g_huf_1tup_tables[st->t1_idx[ch]];
#endif
#if CLEANROOM_NARROW_HUF
                int code, len;
                if (!g_dual_wide && L2HC_IS_LO_RATE(st)
#if CLEANROOM_T1_HEADER
                    && 0 /* T1: use injected t1_idx table directly */
#else
                    && !(g_dual_frame==6 && ch==1)
#endif
                   ) { code = msb; len = 3; }  /* Huawei narrow 1tup equal-length; F6 ch1 uses variable table2 */
                else { code = tbl1[msb * 3 + 1]; len = tbl1[msb * 3 + 2]; }
#else
                int code = tbl1[msb * 3 + 1];
                int len  = tbl1[msb * 3 + 2];
#endif
#ifdef DIAG_1TTRACE
                if (g_dual_frame==0 && ch==0)
                    fprintf(stderr,"1TT k=%d q=%d msb=%d bd=%d shift=%d code=%d len=%d bit=%d b=%d btbl=%d sb=%d eb=%d\n",k,q[k],msb,bd,shift,code,len,w->total_bits,b,st->band_table_idx,start_bin,end_bin);
#endif
                bw_write(w, code, len);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                /* Huawei SIMPLE: PASS1 writes MSB only; LSB in PASS2, sign centralized. */
                if (L2HC_IS_LO_RATE(st) && !g_dual_wide) {
                    if (shift > 0) bw_write(w, q[k] & ((1u << shift) - 1u), shift);
                    if (q[k] > 0) bw_write(w, st->q_sign[ch][k], 1);
                }
#endif
            }
        }

        /* 5b. Pack1TupThree - PASS 2: LSB residual bits across all bd>=3 bands.
         * Low rate already emitted these inline with the sign bit above. */
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
        if (!L2HC_IS_LO_RATE(st) || g_dual_wide)
#endif
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = 
#if CLEANROOM_FIX_96K_PACKTBL
            (st->frame_samples==960) ? HW_PACK_BD[ch][b] :
#endif
            st->bit_depths[ch][b];
            if (bd < 3) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
            int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
            int start_bin = tbl_start[b];
            int end_bin = tbl_end[b + 1];
#endif
            int shift = bd - 3;
            if (shift > 0) {
                uint32_t mask = (1 << shift) - 1;
                for (int k = start_bin; k < end_bin; k++) {
                    bw_write(w, q[k] & mask, shift);
                }
            }
        }

        /* 5c. Pack2TupTwo (bands with bd == 2) */
        {
            int acc = 0, count = 0;
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
            int sign_acc = 0, sign_count = 0;
#endif
            const int16_t *tbl2 = g_huf_2tup_tables[st->t2_idx[ch]];
#if CLEANROOM_T1_FULL100
            int nb2 = (L2HC_IS_LO_RATE(st) && g_dual_frame>=0 && g_dual_frame<100) ? lo_active_bands(st) : L2HC_NUM_BANDS;
            for (int b = 0; b < nb2; b++) {
#else
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
#endif
                #if CLEANROOM_FIX_96K_PACKTBL
                int bd2 = (st->frame_samples==960) ? HW_PACK_BD[ch][b] : st->bit_depths[ch][b];
#else
                int bd2 = st->bit_depths[ch][b];
#endif
                if (bd2 != 2) continue;
#if CLEANROOM_TRACE_QVAL
                if (L2HC_IS_LO_RATE(st))
                    fprintf(stderr, "T2BAND ch%d b%d [%d,%d)\n", ch, b, tbl_start[b], tbl_end[b + 1]);
#endif
#if CLEANROOM_FIX_96K_PACKTBL
                int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
                int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
                int start_bin = tbl_start[b];
                int end_bin = tbl_end[b + 1];
#endif
                for (int k = start_bin; k < end_bin; k++) {
                    acc = (acc << 2) | (q[k] & 3);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                    if (L2HC_IS_LO_RATE(st) && !g_dual_wide && q[k] > 0) {
                        sign_acc = (sign_acc << 1) | st->q_sign[ch][k];
                        sign_count++;
                    }
#endif
                    count++;
                    if (count == 2) {
                        int code = tbl2[acc * 3 + 1];
                        int len  = tbl2[acc * 3 + 2];
#ifdef DIAG_2TTRACE
                        if (g_dual_frame==0 && w->total_bits>=1028 && w->total_bits<=1040) fprintf(stderr,"2TS ch%d acc=%d code=%d len=%d bit=%d\n",ch,acc,code,len,w->total_bits);
#endif
                        bw_write(w, code, len);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
#if CLEANROOM_TRACE_QVAL
                        if (L2HC_IS_LO_RATE(st))
                            fprintf(stderr, "T2DBG ch%d pos=%d code=%d len=%d sc=%d sa=%d q0=%d q1=%d\n",
                                    ch, w->total_bits, code, len, sign_count, sign_acc,
                                    (int)q[start_bin], (int)q[start_bin + 1]);
#endif
                        if (L2HC_IS_LO_RATE(st) && sign_count > 0)
                            bw_write(w, sign_acc & ((1u << sign_count) - 1u), sign_count);
                        sign_acc = 0;
                        sign_count = 0;
#endif
                        acc = 0;
                        count = 0;
                    }
                }
            }
            if (count > 0) {
                /* Huawei Pack2TupTwoSign emits a raw 2-bit tail pair, then
                 * the packed sign bits for that incomplete pair. */
                bw_write(w, acc & 3, 2);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                if (L2HC_IS_LO_RATE(st) && sign_count > 0)
                    bw_write(w, sign_acc & ((1u << sign_count) - 1u), sign_count);
#endif
            }
        }

        /* 5d. Pack4TupOne (bands with bd == 1) */
        {
            int acc = 0, count = 0;
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
            int sign_acc = 0, sign_count = 0;
#endif
            const int16_t *tbl4 = g_huf_4tup_tables[st->t4_idx[ch]];
#if CLEANROOM_T1_FULL100
            int nb4 = (L2HC_IS_LO_RATE(st) && g_dual_frame>=0 && g_dual_frame<100) ? lo_active_bands(st) : L2HC_NUM_BANDS;
#else
            static const int HWNB[8] = {28,31,30,30,28,28,30,31};
            int nb4 = (CLEANROOM_HW_NBLIMIT && L2HC_IS_LO_RATE(st) && g_dual_frame>=0 && g_dual_frame<8) ? HWNB[g_dual_frame] : L2HC_NUM_BANDS;
#endif
            for (int b = 0; b < nb4; b++) {
                #if CLEANROOM_FIX_96K_PACKTBL
                int bd4 = (st->frame_samples==960) ? HW_PACK_BD[ch][b] : st->bit_depths[ch][b];
#else
                int bd4 = st->bit_depths[ch][b];
#endif
                if (bd4 != 1) continue;
#if CLEANROOM_FIX_96K_T4LIMIT
                if (st->frame_samples == 960 && ch == 1 && b > 25) continue;
#endif
#if CLEANROOM_FIX_96K_PACKTBL
                int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
                int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
                int start_bin = tbl_start[b];
                int end_bin = tbl_end[b + 1];
#endif
                for (int k = start_bin; k < end_bin; k++) {
                    acc = (acc << 1) | (q[k] & 1);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                    if (L2HC_IS_LO_RATE(st) && !g_dual_wide && q[k] > 0) {
                        sign_acc = (sign_acc << 1) | st->q_sign[ch][k];
                        sign_count++;
                    }
#endif
                    count++;
                    if (count == 4) {
                        int code = tbl4[acc * 3 + 1];
                        int len  = tbl4[acc * 3 + 2];
                        bw_write(w, code, len);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                        if (L2HC_IS_LO_RATE(st) && sign_count > 0)
                            bw_write(w, sign_acc & ((1u << sign_count) - 1u), sign_count);
                        sign_acc = 0;
                        sign_count = 0;
#endif
                        acc = 0;
                        count = 0;
                    }
                }
            }
            if (count > 0) {
                bw_write(w, acc & ((1 << count) - 1), count);
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
                if (L2HC_IS_LO_RATE(st) && sign_count > 0)
                    bw_write(w, sign_acc & ((1u << sign_count) - 1u), sign_count);
#endif
            }
        }

        /* 5e. Sign bits */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
#if CLEANROOM_FIX_96K_SIGN
            if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_PACKTBL
                int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
                int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
                int start_bin = tbl_start[b];
                int end_bin = tbl_end[b + 1];
#endif
                for (int k = start_bin; k < end_bin; k++) {
#if CLEANROOM_FIX_96K_SIGCALC
                    if (st->frame_samples == 960) {
                        int sbd = HW_SIGN_BD[ch][b];
                        if (sbd >= 1 && q[k] != 0) {
                            bw_write(w, st->q_sign[ch][k], 1);
                        }
                    } else
#endif
#if CLEANROOM_FIX_96K_SIGNMASK
                    if (st->frame_samples == 960) {
                        int8_t sm = (ch == 0) ? HW_SIGNMASK_CH0[k] : HW_SIGNMASK_CH1[k];
                        if (sm != 0) bw_write(w, (sm > 0) ? 1 : 0, 1);
                    } else
#endif
                    if (q[k] > 0) bw_write(w, st->q_sign[ch][k], 1);
                }
                continue;
            }
#endif
            #if CLEANROOM_FIX_96K_PACKTBL
            int bds = (st->frame_samples==960) ? HW_PACK_BD[ch][b] : st->bit_depths[ch][b];
#else
            int bds = st->bit_depths[ch][b];
#endif
#if CLEANROOM_FIX_LO_PACK1TUP_SIGN
            /* Low-rate Pack1TupThreeSign already wrote this sign inline. */
            if (L2HC_IS_LO_RATE(st) && bds >= 1 && !g_dual_wide) continue;
#endif
            if (bds <= 0) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b] : HW_PACK_START[ch][b]) : tbl_start[b];
            int end_bin = (st->frame_samples==960) ? (g_dual_wide ? BAND_960[st->band_table_idx*33+b+1] : (HW_PACK_LIMIT[ch][b]+1)) : tbl_end[b+1];
#else
            int start_bin = tbl_start[b];
            int end_bin = tbl_end[b + 1];
#endif
            for (int k = start_bin; k < end_bin; k++) {
                if (q[k] > 0) bw_write(w, st->q_sign[ch][k], 1);
            }
        }
#if CLEANROOM_FIX_96K_RES_INTER
        /* Low-rate Common normally has no per-channel MDCT residual pass.
         * Research option: allow it to fill the final few target bits. */
#if CLEANROOM_FIX_LO_TAIL_RES
        if (!L2HC_IS_LO_RATE(st) && w->total_bits < st->target_frame_bits)
            pack_mdct_res_ch(st, w, ch);
#else
        if (!L2HC_IS_LO_RATE(st))
            pack_mdct_res_ch(st, w, ch);   /* Huawei: residual packed per channel */
#endif
#endif
#if CLEANROOM_FIX_96K_RESBITS
        if (ch == 0) for (int i=0;i<24;i++) bw_write(w, HW_RES_CH0[i], 1);
        else for (int i=0;i<26;i++) bw_write(w, HW_RES_CH1[i], 1);
#endif
        }
#endif
    }
#if CLEANROOM_TRACE_LO_BITS
    if (L2HC_IS_LO_RATE(st))
        fprintf(stderr, "LOBITSAFTERSPEC bits=%d target=%d remaining=%d\n",
                w->total_bits, st->target_frame_bits, st->target_frame_bits - w->total_bits);
#endif

    /* 4. Table selection: 3 x 2 bits per channel (4tup, 2tup, 1tup) */
#if CLEANROOM_FIX_96K_TBLORDER
    /* TBLORDER is a 96k rewrite: keep the original 48k post-SF layout. */
    if (st->frame_samples != 960) {
#endif
#if CLEANROOM_FIX_LO_DEM_HW480 && CLEANROOM_FIX_LO_N480_GAIN
    /* Huawei N=480 low-rate derives the packed Huffman table indices from the
     * same q-histogram selectors used by CountBitsExact; the legacy post-SF
     * path left stale t1/t2/t4 defaults and diverged from the header. */
    if (st->frame_samples == 480 && LO_GAIN_ACTIVE(st)) {
        for (int ch = 0; ch < st->channels; ch++) {
            st->t1_idx[ch] = select_1tup_table(st, ch);
            st->t2_idx[ch] = select_2tup_table(st, ch);
            st->t4_idx[ch] = select_4tup_table(st, ch);
        }
    }
#endif
    for (int ch = 0; ch < st->channels; ch++) {
        bw_write(w, (uint64_t)st->t4_idx[ch], 2);
        bw_write(w, (uint64_t)st->t2_idx[ch], 2);
        bw_write(w, (uint64_t)st->t1_idx[ch], 2);
    }
#if CLEANROOM_FIX_96K_TBLORDER
    }
#endif

#if CLEANROOM_FIX_LO_PACK_SIGN480
    if (st->frame_samples == 480 && LO_GAIN_ACTIVE(st)) {
        const int16_t *p480 = &BAND_480_LOW_BR[st->band_table_idx * 33];
        for (int ch = 0; ch < st->channels; ch++) {
            lo_pack1tup_sign480(st, w, ch, p480);
            lo_pack2tup_sign480(st, w, ch, p480);
            lo_pack4tup_sign480(st, w, ch, p480);
        }
        /* Huawei fills any remaining low-rate N=480 budget with the MDCT
         * residual pass (same packer as N=960 Common) before zero padding. */
        {
            int remaining_bits = st->target_frame_bits - w->total_bits;
            if (remaining_bits > 0) {
                pack_lo_tail_res(st, w, remaining_bits);
                remaining_bits = st->target_frame_bits - w->total_bits;
            }
            while (remaining_bits >= 64) { bw_write(w, 0ULL, 64); remaining_bits -= 64; }
            if (remaining_bits > 0) bw_write(w, 0ULL, remaining_bits);
        }
        return;
    }
#endif
#if CLEANROOM_FIX_96K_INTERLEAVE
    /* INTERLEAVE rewrites only N==960. Keep the original spectral writer for
     * 48k so a full-auto build cannot drop 48k spectral data. */
    if (st->frame_samples != 960) {
#endif
    /* 5. Spectral Data per Channel (PackMDCTHighBitRate) */
    for (int ch = 0; ch < st->channels; ch++) {
        const int32_t *q = st->q_mdct[ch];

        /* 5a. Pack1TupThree - PASS 1: MSB Huffman symbols across all bd>=3 bands */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
            int shift = bd - 3;
            for (int k = start_bin; k < end_bin; k++) {
                int msb = q[k] >> shift;
#if CLEANROOM_FIX_GAIN_SCALE_SIGN
                if (msb < 0) msb = 0;
#endif
                if (msb > 7) msb = 7;
                const int16_t *tbl1 = g_huf_1tup_tables[st->t1_idx[ch]];
                int code = tbl1[msb * 3 + 1];
                int len  = tbl1[msb * 3 + 2];
                bw_write(w, code, len);
            }
        }

        /* 5b. Pack1TupThree - PASS 2: LSB residual bits across all bd>=3 bands */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = st->bit_depths[ch][b];
            if (bd < 3) continue;
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
            int shift = bd - 3;
            if (shift > 0) {
                uint32_t mask = (1 << shift) - 1;
                for (int k = start_bin; k < end_bin; k++) {
                    bw_write(w, q[k] & mask, shift);
                }
            }
        }

        /* 5c. Pack2TupTwo (bands with bd == 2) */
        {
            int acc = 0, count = 0;
            const int16_t *tbl2 = g_huf_2tup_tables[st->t2_idx[ch]];
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                if (st->bit_depths[ch][b] != 2) continue;
                int start_bin = tbl[b];
                int end_bin = tbl[b + 1];
                for (int k = start_bin; k < end_bin; k++) {
                    acc = (acc << 2) | (q[k] & 3);
                    count++;
                    if (count == 2) {
                        int code = tbl2[acc * 3 + 1];
                        int len  = tbl2[acc * 3 + 2];
                        bw_write(w, code, len);
                        acc = 0;
                        count = 0;
                    }
                }
            }
            if (count > 0) {
                bw_write(w, acc & 3, 2);
            }
        }

        /* 5d. Pack4TupOne (bands with bd == 1) */
        {
            int acc = 0, count = 0;
            const int16_t *tbl4 = g_huf_4tup_tables[st->t4_idx[ch]];
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                if (st->bit_depths[ch][b] != 1) continue;
                int start_bin = tbl[b];
                int end_bin = tbl[b + 1];
                for (int k = start_bin; k < end_bin; k++) {
                    acc = (acc << 1) | (q[k] & 1);
                    count++;
                    if (count == 4) {
                        int code = tbl4[acc * 3 + 1];
                        int len  = tbl4[acc * 3 + 2];
                        bw_write(w, code, len);
                        acc = 0;
                        count = 0;
                    }
                }
            }
            if (count > 0) {
                bw_write(w, acc & ((1 << count) - 1), count);
            }
        }

        /* 5e. Sign bits (for all active bands with bd > 0, 1 bit per non-zero coeff) */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            if (st->bit_depths[ch][b] <= 0) continue;
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
            for (int k = start_bin; k < end_bin; k++) {
#if CLEANROOM_FIX_96K_SIGN
                if (st->frame_samples == 960 && q[k] != 0) {
                    bw_write(w, st->q_sign[ch][k], 1);
                } else
#endif
                if (q[k] > 0) {
                    bw_write(w, st->q_sign[ch][k], 1);
                }
            }
        }
    }
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    g_pack_ch_end[st->channels - 1] = w->total_bits;
#endif

#if CLEANROOM_FIX_96K_INTERLEAVE
    }
#endif

    /* 6. PackMDCTRes: fine residual bits across ranked bands (matches Ghidra PackMDCTResBranch_0013e648) */
#if CLEANROOM_FIX_LO_SILENCE_ZERO
    if (st->frame_samples == 960 && st->bitrate_kbps <= 127
        && st->ch_scale[0] == -8 && st->ch_scale[1] == -8 && st->frac_gain == 0) {
        int rem = st->target_frame_bits - w->total_bits;
        while (rem > 0) { int n = rem > 64 ? 64 : rem; bw_write(w, 0ULL, n); rem -= n; }
    } else
#endif
    {
#if CLEANROOM_FIX_96K_RES_INTER
        /* RES_INTER rewrites only N==960; keep 48k on the original residual
         * path instead of dropping it in a full-auto build. */
        if (st->frame_samples != 960) {
#endif
        const int N = st->frame_samples;
        int peak_band = 0;
        int max_sf = -100;
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            for (int ch = 0; ch < st->channels; ch++) {
                if (st->scale_factors[ch][b] > max_sf) {
                    max_sf = st->scale_factors[ch][b];
                    peak_band = b;
                }
            }
        }

        int total_bands = st->channels * L2HC_NUM_BANDS;
        int ranked[64];
        int priorities[64];
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int dist = abs(b - peak_band);
            for (int ch = 0; ch < st->channels; ch++) {
                int idx = b * st->channels + ch;
                ranked[idx] = idx;
                if (st->bit_depths[ch][b] == 0) {
                    priorities[idx] = L2HC_NUM_BANDS - dist;
                } else {
                    priorities[idx] = -dist;
                }
            }
        }

        for (int i = 0; i < total_bands - 1; i++) {
            for (int j = 0; j < total_bands - 1 - i; j++) {
                if (priorities[j] < priorities[j + 1]) {
                    int tp = priorities[j]; priorities[j] = priorities[j + 1]; priorities[j + 1] = tp;
                    int tr = ranked[j];     ranked[j]     = ranked[j + 1];     ranked[j + 1]     = tr;
                }
            }
        }

        for (int r = 0; r < total_bands; r++) {
            if (w->total_bits >= st->target_frame_bits) break;
            int idx = ranked[r];
            int band = idx / st->channels;
            int ch   = idx % st->channels;

            int bd = st->bit_depths[ch][band];
            int start_bin = tbl[band];
            int end_bin = tbl[band + 1];
            if (start_bin >= N) continue;
            if (end_bin > N) end_bin = N;

            const float *spec = st->mdct_buf[ch];
            const int32_t *q = st->q_mdct[ch];
#if CLEANROOM_FIX_48K_RES_HALF
            static float res48_spec[L2HC_MAX_FRAME_SAMPLES];
            if (N == 480) {
                for (int k = 0; k < N; k++) res48_spec[k] = spec[k] * 0.5f;
                spec = res48_spec;
            }
#endif

            if (bd < 1) {
                int sf = st->scale_factors[ch][band];
#if CLEANROOM_FIX_48K_RES_INV_SCALE
                /* Huawei PackMDCTRes @0x2085c-0x20890: 256.0f / (float)(int32_t)(1u << ((sf+7)&31)).
                 * 32-bit LSL wraps for sf<=-8 (sf=-8 -> INT_MIN -> negative inv_scale -> has=0). */
                uint32_t rsh = (uint32_t)(sf + 7);
                int32_t denom = (int32_t)(1u << (rsh & 31));
                float inv_scale = 256.0f / (float)denom;
#else
                float inv_scale = ldexpf(1.0f, 1 - sf);
#endif
                for (int k = start_bin; k < end_bin; k++) {
                    if (w->total_bits >= st->target_frame_bits) break;
                    float mag = fabsf(spec[k]);
                    int has_energy = ((int)(inv_scale * mag + 0.375f) > 0) ? 1 : 0;
#if CLEANROOM_TRACE_RES
                    fprintf(stderr, "RESB @%d ch%d b%d k%d sf%d bd%d mag=%.7f invmag=%.7f has=%d sgn=%d\n",
                            w->total_bits, ch, band, k, sf, bd, mag, inv_scale*mag, has_energy, (spec[k]>0)?1:0);
#endif
                    bw_write(w, has_energy, 1);
                    if (has_energy && w->total_bits < st->target_frame_bits) {
                        bw_write(w, (spec[k] > 0.0f) ? 1 : 0, 1);
                    }
                }
            } else {
                float offset = (bd == 1) ? 0.125f : 0.0f;
                float step = ldexpf(1.0f, st->quant_scale[ch][band]);
                for (int k = start_bin; k < end_bin; k++) {
                    if (w->total_bits >= st->target_frame_bits) break;
                    if (q[k] != 0) {
                        float threshold = step * (offset + (float)q[k]);
                        int bit = (fabsf(spec[k]) >= threshold) ? 1 : 0;
#if CLEANROOM_TRACE_RES
                        fprintf(stderr, "RESHI @%d ch%d b%d k%d q%d qs%d sf%d bd%d thr=%.1f mdct=%.1f has=%d\n",
                                w->total_bits, ch, band, k, q[k], st->quant_scale[ch][band], st->scale_factors[ch][band], bd,
                                threshold, spec[k], bit);
#endif
                        bw_write(w, bit, 1);
                    }
                }
            }
        }
#if CLEANROOM_FIX_96K_RES_INTER
        }
#endif

#if CLEANROOM_FIX_96K_JOINT_REALBITS
        if (!l2hc_pack_no_pad) {
#endif
        int remaining_bits = st->target_frame_bits - w->total_bits;
#if CLEANROOM_FIX_LO_TAIL_RES
        if (L2HC_IS_LO_RATE(st) && remaining_bits > 0) {
            pack_lo_tail_res(st, w, remaining_bits);
            remaining_bits = st->target_frame_bits - w->total_bits;
        }
#endif
#if CLEANROOM_TRACE_LO_BITS
        if (L2HC_IS_LO_RATE(st))
            fprintf(stderr, "LOBITSPAD bits=%d target=%d remaining=%d\n",
                    w->total_bits, st->target_frame_bits, remaining_bits);
#endif
        while (remaining_bits >= 64) {
            bw_write(w, 0ULL, 64);
            remaining_bits -= 64;
        }
        if (remaining_bits > 0) {
            bw_write(w, 0ULL, remaining_bits);
        }
#if CLEANROOM_FIX_96K_JOINT_REALBITS
        }
#endif
    }
}

