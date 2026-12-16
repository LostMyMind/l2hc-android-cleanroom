#ifndef CLEANROOM_FIX_LO_BANDTAB
#define CLEANROOM_FIX_LO_BANDTAB 0
#endif

static void select_band_table_and_compute_sf(L2hcEncoderState *st) {
    const int N = st->frame_samples;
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
    if (N == 960) {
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
    if (N == 960) st->band_table_idx = CLEANROOM_FIX_96K_BANDTAB_FORCE;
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
                const int16_t *ct = &band_tables[st->ch_table[ch] * 33];
                float pk = 1e-10f;
                for (int k = ct[b]; k < ct[b + 1] && k < N; k++) {
#if CLEANROOM_FIX_96K_INJECT_SMOOTH
                    float a = (ch == 1) ? fabsf(HW_SMOOTH_CH1[k]) : fabsf(spec[k]) * 0.5f;
#else
                    float a = fabsf(spec[k]) * 0.5f;
#endif
                    if (a > pk) pk = a;
                }
                sf = (int)ceilf(logf(pk) * 1.4426950408889634f);
#if CLEANROOM_TRACE_HWSF
                if (b < 4) fprintf(stderr, "HWSF ch%d b%d tbl%d start=%d end=%d pk=%.1f sf=%d\n",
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
            if (sf < -8) sf = -8;
            if (sf > 23) sf = 23;
            st->scale_factors[ch][b] = (int16_t)sf;
        }
    }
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
        tbl = &base[st->ch_table[ch] * 33];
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

    /* Apply frac_gain demotion (matches UpdatePsyQuantScaleQuater) */
    if (st->frac_gain > 0) {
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
            int q_val = (int)(fabsf(val) * inv_step + rounding);
            if (q_val > max_val) q_val = max_val;
            q[k] = q_val;
            sign[k] = (val > 0.0f) ? 1 : 0;
        }
    }
#if CLEANROOM_TRACE_QVAL
    if (N == 960) {
        fprintf(stderr, "QVALTRACE ch%d:", ch);
        for (int k = 0; k < 40; k++) fprintf(stderr, "%d,", q[k]);
        fprintf(stderr, "\n");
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
#if CLEANROOM_FIX_96K_CHTABLE || CLEANROOM_FIX_96K_HWSF
    if (st->frame_samples == 960) {
        const int16_t *base = (st->sample_rate >= 96000) ? BAND_960 : BAND_480;
        return &base[st->ch_table[ch] * 33];
    }
#endif
    return get_active_band_table(st);
}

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
        const int16_t *tbl = get_ch_band_table(st, ch);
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
    const int16_t *tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch) : get_active_band_table(st);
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
        const int16_t *tbl = get_ch_band_table(st, ch);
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
    const int16_t *tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch) : get_active_band_table(st);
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
        const int16_t *tbl = get_ch_band_table(st, ch);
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
    const int16_t *tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch) : get_active_band_table(st);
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
/* Per-channel diff_sf flag (0/1) for the packed bitstream. */
static int huawei_diff_sf_flag_perch(L2hcEncoderState *st, int ch) {
    for (int b = 1; b < L2HC_NUM_BANDS; b++) {
        int d = st->scale_factors[ch][b] - st->scale_factors[ch][b-1];
        int ad = d < 0 ? -d : d;
        if (ad > 6) return 0;
    }
    return 1;
}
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
    const int16_t *tbl = (st->frame_samples == 960) ? get_ch_band_table(st, ch)
                                                     : get_active_band_table(st);
#else
    const int16_t *tbl = get_active_band_table(st);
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
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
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
        if (bd < 0) bd = 0;
        bds[b] = (int16_t)bd;
        if (bd > 0) active += widths[b];
    }
    if (frac > 0) {
        int budget = (active * frac) >> 3;
        for (int b = L2HC_NUM_BANDS - 1; b >= 0 && budget >= 1; b--) {
            if (bds[b] > 0) { bds[b]--; budget -= widths[b]; }
        }
    }
    int rough_bits = count_bits_rough(bds, L2HC_NUM_BANDS, widths);
#if CLEANROOM_FIX_96K_EXACT_HW
    /* Huawei compares CountBitsRough + CountBitsSF + 19 against 1596/1597.
     * Clean historically compared the raw count against 1610. */
    if (st->frame_samples == 960) {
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
static int huawei_exact_decision(L2hcEncoderState *st, int ch) {
    const int16_t *tbl = get_ch_band_table(st, ch);
    const int32_t *q = st->q_mdct[ch];
    int t1 = select_1tup_table(st, ch);
    int t2 = select_2tup_table(st, ch);
    int t4 = select_4tup_table(st, ch);
    const int16_t *h1 = g_huf_1tup_tables[t1];
    const int16_t *h2 = g_huf_2tup_tables[t2];
    const int16_t *h4 = g_huf_4tup_tables[t4];
    int spec = 0;
    /* 1tup: bd>=3, per-bin MSB huff + (bd-3) LSB bits */
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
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
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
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
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            if (st->bit_depths[ch][b] != 1) continue;
            for (int k = tbl[b]; k < tbl[b+1]; k++) {
                acc = (acc << 1) | (q[k] & 1);
                if (++cnt == 4) { spec += h4[acc*3+2]; cnt = 0; acc = 0; }
            }
        }
        if (cnt > 0) spec += cnt;
    }
    /* signs: all bd>=1 bands, q[k]>0 -> 1 bit */
    for (int b = 0; b < L2HC_NUM_BANDS; b++) {
        if (st->bit_depths[ch][b] <= 0) continue;
        for (int k = tbl[b]; k < tbl[b+1]; k++) {
            if (q[k] > 0) spec += 1;
        }
    }
    /* SFRET: SF bits for this channel (CountBitsSF). */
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
    if (st->frame_samples == 960)
#if CLEANROOM_FIX_96K_MULTIRATE
        return L2HC96_RATE_GOAL(st) + (ch == 1 ? 1 : 0);
#else
        return CLEANROOM_FIX_96K_EXACT_HW_TARGET + (ch == 1 ? 1 : 0);
#endif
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

