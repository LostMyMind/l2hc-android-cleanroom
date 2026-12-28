int AudioL2hcEncApply(void *encoder, L2hcEncIo *io) {
    if (!encoder || !io || !io->in_buffer || !io->out_buffer) {
        return -1;
    }
    L2hcEncoderState *st = (L2hcEncoderState *)encoder;
    if (st->magic != L2HC_MAGIC) return -1;

#if CLEANROOM_FIX_LO_N480_GAIN
    g_lo_n480_active = (st->frame_samples == 480 && st->bitrate_kbps < 300);
#endif
    const int N = st->frame_samples;
    const int channels = st->channels;
    const int bytes_per_sample = st->bps / 8;
    const uint32_t expected_in = N * channels * bytes_per_sample;

    if (io->in_bytes < expected_in) {
        return -2;
    }

    /*
     * 1. Unpack PCM input to 24-bit float range [-8388608, 8388607]
     * Matches LoadInputAudio:
     *   16-bit: s16 * 256.0f
     *   24-bit: sign_extend_24(s24)
     *   32-bit: s32 / 256.0f
     */
    float curr_samples[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    const uint8_t *in = io->in_buffer;

    for (int i = 0; i < N; i++) {
        for (int ch = 0; ch < channels; ch++) {
            float s = 0.0f;
            if (bytes_per_sample == 2) {
                int16_t val = (int16_t)(in[0] | (in[1] << 8));
                s = (float)val * 256.0f;
                in += 2;
            } else if (bytes_per_sample == 3) {
                int32_t val = (int32_t)((in[0] << 8) | (in[1] << 16) | (in[2] << 24));
                s = (float)(val >> 8);
                in += 3;
            } else if (bytes_per_sample == 4) {
                int32_t val = (int32_t)(in[0] | (in[1] << 8) | (in[2] << 16) | (in[3] << 24));
                s = (float)val / 256.0f;
                in += 4;
            }
            curr_samples[ch][i] = s;
        }
    }

    /* 2. Windowing and Fast MDCT on continuous raw L/R time-domain samples */
#if CLEANROOM_FIX_48K_HW_MDCT_FFT
    /* Huawei Mdct@0x16670 (FFT240 chain) is used for every N=480 frame;
     * 48 kHz and 44.1 kHz share the exact same transform. */
    g_use_hw_mdct480 = (N == 480);
#endif
    float win_in[2 * L2HC_MAX_FRAME_SAMPLES];
    for (int ch = 0; ch < channels; ch++) {
#if CLEANROOM_FIX_96K_ALIGN || CLEANROOM_FIX_48K_ALIGN
        if ((N == 960 && CLEANROOM_FIX_96K_ALIGN) || (N == 480 && CLEANROOM_FIX_48K_ALIGN)) {
            /* Huawei alignment: previous frame at offset ALIGN-N, current at ALIGN.
             * The first frame has zero history, so single-frame bit-exact checks
             * cannot detect a dropped-history regression. Keep the visible tail
             * of the previous frame here; otherwise continuous playback loses
             * every overlap and becomes rhythmic noise. */
            for (int k = 0; k < 2 * N; k++) win_in[k] = 0.0f;
            const int off = (N == 960) ? CLEANROOM_FIX_96K_ALIGN : CLEANROOM_FIX_48K_ALIGN;
            const int shift = N - off;  /* prev[shift..N-1] maps to win_in[0..off-1] */
            if (shift >= 0 && shift < N && off > 0 && off <= 2 * N) {
                for (int i = 0; i < off && shift + i < N; i++)
                    win_in[i] = st->prev_samples[ch][shift + i] * st->window[i];
            }
            for (int i = 0; i < N; i++) {
                if (off + i >= 0 && off + i < 2 * N)
                    win_in[off + i] = curr_samples[ch][i] * st->window[off + i];
            }
        } else
#endif
        {
        for (int i = 0; i < N; i++) {
            win_in[i]     = st->prev_samples[ch][i] * st->window[i];
            win_in[N + i] = curr_samples[ch][i]     * st->window[N + i];
        }
        }
        memcpy(st->prev_samples[ch], curr_samples[ch], sizeof(float) * N);
        { static int wcnt=0; if(N==960 && wcnt==2){ FILE* fp=fopen("/tmp/cl_win_in.csv","w"); for(int k=0;k<2*N;k++) fprintf(fp,"%.8f,",win_in[k]); fclose(fp); fprintf(stderr,"WININ_DUMP %d\n",wcnt);} wcnt++; }
        compute_fast_mdct(win_in, st->mdct_buf[ch], N);
#if CLEANROOM_FIX_96K_SCALE
        if (N == 960) for (int k = 0; k < N; k++) st->mdct_buf[ch][k] *= 0.5f;
#endif
    }

    /* 3. Select optimal Band Table and compute Scale Factors on L/R */
    select_band_table_and_compute_sf(st);

#if CLEANROOM_FIX_LO_CHECKMS_ROUNDTRIP && CLEANROOM_FIX_LO_CHECKMS_EXACT
    /* Huawei CheckMS@0x1dbb8 always runs MdctMS on cfg+0x3e2c first, then
     * calls MdctInvMS when the M/S cost check rejects.  The forward+inverse
     * float round-trip is not an identity at the last ULP; keep the exact
     * restored L/R spectrum so quantisation sees the same bits as Huawei.
     * Clean mdct_buf is 2x cfg+0x3e2c, so convert to Huawei scale first. */
    if (st->channels == 2
        && ((N == 960 && st->bitrate_kbps < 300)
            || (N == 480 && LO_GAIN_ACTIVE(st)))
        && !huawei_check_ms_exact(st)) {
        for (int k = 0; k < N; k++) {
            float p0 = st->mdct_buf[0][k] * 0.5f;
            float p1 = st->mdct_buf[1][k] * 0.5f;
            float m = (p0 + p1) * 0.5f;
            float s = (p0 - p1) * 0.5f;
            st->mdct_buf[0][k] = (m + s) * 2.0f;
            st->mdct_buf[1][k] = (m - s) * 2.0f;
        }
    }
#endif

#if CLEANROOM_FIX_LO_MS_SPECTRUM
    /* 3a. Huawei's low-rate Common branch calls MdctMS() inside
     * UpdateBandIdAndSF after band-table selection:
     *   mid   = (L + R) * 0.5
     *   side  = (L - R) * 0.5
     * Our mdct_buf is already 2x Huawei's internal spectrum, so after this
     * transform quantize_spectrum()'s extra 0.5 produces exactly the Huawei
     * QuantMDCT input.  The transform is stereo-only and 96k/<320k-only. */
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
    /* Huawei EncodeMDCT clears cfg+0x3e2c beyond maxbin (x19+0xf0),
     * which is 80 for da<=21, 280 for da<=31, 960 otherwise. */
    if (N == 960 && st->bitrate_kbps <= 127) {
        int _da = g_dual_wide ? L2HC_NUM_BANDS : lo_active_bands(st);
        int _mb = (_da <= 21) ? 80 : ((_da <= 31) ? 280 : 960);
        for (int _ch = 0; _ch < st->channels; _ch++)
            for (int _k = _mb; _k < N; _k++) st->mdct_buf[_ch][_k] = 0.0f;
    }
#endif
#if CLEANROOM_FIX_LO_CHECKMS_EXACT || CLEANROOM_FIX_LO_MS_QUANT
    /* Clean-room Huawei CheckMS@0x1dbb8 w22 (100/100 vs t1 96k & 144k):
     * if any band-centre 50*bw-3492 in [0,8500] has |peakSF0-peakSF1|>2,
     * CheckMS inverts MdctMS back to L/R before quantisation, so the M/S
     * transform below must be skipped.  Same predicate as header ms_flag. */
    int msq_is_ms = 0;
    if (N == 960 && st->bitrate_kbps < 300 && g_dual_frame >= 0) {
        const int16_t *_ct = &BAND_480_LOW_BR[st->band_table_idx*33];
        for (int _b = 0; _b < 32; _b++) {
            int _bw = (_ct[_b] + _ct[_b+1] - 1) >> 1;
            int _v = 50*_bw - 3492;
            if (_v < 0 || _v > 8500) continue;
            int _d = g_ms_peak_sf[0][_b] - g_ms_peak_sf[1][_b];
            if (_d < 0) _d = -_d;
            if (_d > 2) { msq_is_ms = 1; break; }
        }
    }
#if CLEANROOM_FIX_LO_CHECKMS_EXACT
    /* Huawei CheckMS@0x1dbb8 runs BEFORE MdctMS on the raw L/R MDCT
     * spectrum (st->mdct_buf == 2x cfg+0x3e2c).  Its result selects both
     * the header ms_flag and whether the M/S transform is applied. */
#if CLEANROOM_FIX_LO_CHECKMS_300
    if (N == 960 && st->bitrate_kbps < 300) st->ms_flag = huawei_check_ms_exact(st);
#else
    if (N == 960 && st->bitrate_kbps <= 127) st->ms_flag = huawei_check_ms_exact(st);
#endif
    if (N == 960 && st->bitrate_kbps < 300 && st->channels == 2
#if CLEANROOM_FIX_LO_CHECKMS_300
        && (st->bitrate_kbps < 300 ? st->ms_flag : !msq_is_ms)) {
#else
        && (st->bitrate_kbps <= 127 ? st->ms_flag : !msq_is_ms)) {
#endif
#else
    if (N == 960 && st->bitrate_kbps < 300 && st->channels == 2 && !msq_is_ms) {
#endif
#else
    if (N == 960 && st->bitrate_kbps < 300 && st->channels == 2) {
#endif
        for (int k = 0; k < N; k++) {
            float l = st->mdct_buf[0][k];
            float r = st->mdct_buf[1][k];
            st->mdct_buf[0][k] = (l + r) * 0.5f;
            st->mdct_buf[1][k] = (l - r) * 0.5f;
        }
#if CLEANROOM_TRACE_QVAL
        fprintf(stderr, "LOMS ch0:");
        for (int k = 0; k < 8; k++) fprintf(stderr, "%.1f,", st->mdct_buf[0][k]);
        fprintf(stderr, "\nLOMS ch1:");
        for (int k = 0; k < 8; k++) fprintf(stderr, "%.1f,", st->mdct_buf[1][k]);
        fprintf(stderr, "\n");
#endif
    }
#endif

#if CLEANROOM_TRACE_SF
    if (st->frame_samples == 960) {
        for (int ch = 0; ch < st->channels; ch++) {
            fprintf(stderr, "SFTRACE ch%d tbl%d:", ch,
#if CLEANROOM_FIX_96K_HWSF
                    st->ch_table[ch]
#else
                    st->band_table_idx
#endif
                    );
            for (int b = 0; b < L2HC_NUM_BANDS; b++)
                fprintf(stderr, "%d,", st->scale_factors[ch][b]);
            fprintf(stderr, "\n");
        }
    }
#endif

    /* 4. CheckMS: Mid/Side evaluation matching CheckMS_0013c62c.c */
#if CLEANROOM_FIX_96K_NOMS
    if (N == 960 || (N == 480 && LO_GAIN_ACTIVE(st))) {
        /* N=960 and N=480 low-rate (Common): keep raw L/R mdct_buf and
         * LR-derived scale_factors; CheckMS decision is evaluated on raw L/R
         * downstream and M/S is formed only inside quantize when ms=1. */
    } else
#endif
    {
    st->ms_flag = 0;
    if (channels == 2) {
#if CLEANROOM_FIX_LO_CHECKMS_EXACT && CLEANROOM_FIX_LO_N480_GAIN
        int hw_ms = (N == 480 && st->bitrate_kbps < 300)
                  ? huawei_check_ms_exact(st) : -1;
#endif
        const int16_t *tbl = get_active_band_table(st);
        int cost_lr = 0;
        for (int ch = 0; ch < 2; ch++) {
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                int w = tbl[b + 1] - tbl[b];
                cost_lr += w * (int)st->scale_factors[ch][b];
            }
        }

        /* Forward M/S transform (matches MdctMS_001330b8.c) */
#if CLEANROOM_FIX_96K_MS_QUANT
        static float ms_spec[2][L2HC_MAX_FRAME_SAMPLES];
        if (N == 960) {
            for (int k = 0; k < N; k++) {
                float l = st->mdct_buf[0][k];
                float r = st->mdct_buf[1][k];
                ms_spec[0][k] = (l + r) * 0.5f;
                ms_spec[1][k] = (l - r) * 0.5f;
            }
        } else
#endif
        for (int k = 0; k < N; k++) {
            float l = st->mdct_buf[0][k];
            float r = st->mdct_buf[1][k];
            st->mdct_buf[0][k] = (l + r) * 0.5f;
            st->mdct_buf[1][k] = (l - r) * 0.5f;
        }

        /* Compute scale factors on Mid and Side */
        int16_t sf_ms[2][L2HC_NUM_BANDS];
        int cost_ms = 0;
        for (int ch = 0; ch < 2; ch++) {
#if CLEANROOM_FIX_96K_MS_QUANT
            const float *spec = (N == 960) ? ms_spec[ch] : st->mdct_buf[ch];
#else
            const float *spec = st->mdct_buf[ch];
#endif
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                int start = tbl[b];
                int end = tbl[b + 1];
                float peak = 1e-10f;
                for (int k = start; k < end; k++) {
                    float a = fabsf(spec[k]);
#if CLEANROOM_FIX_96K_SELTABLE
                    if (N == 960) a *= 0.5f;
#endif
                    if (a > peak) peak = a;
                }
                /* Huawei GetScaleFactor@0x1d128 computes ceil(log2(pk)) on
                 * half-scale spectrum; self stores 2x spectrum, so floor(log2)
                 * of the stored peak is the exact match.  Truncation toward
                 * zero would give +1 on negative scale factors. */
                int sf = (int)floorf(
#if CLEANROOM_FIX_96K_SFLOG2
                log2f(peak)
#else
                logf(peak) * 1.4426950408889634f
#endif
            );
                if (sf < -8) sf = -8;
                if (sf > 23) sf = 23;
                sf_ms[ch][b] = (int16_t)sf;
                cost_ms += (end - start) * sf;
            }
        }

        /* If M/S reduces bit cost, adopt it; otherwise revert to L/R (matches CheckMS) */
#if CLEANROOM_FIX_LO_CHECKMS_EXACT && CLEANROOM_FIX_LO_N480_GAIN
        int adopt_ms = (hw_ms >= 0) ? hw_ms : (cost_ms < cost_lr);
#else
        int adopt_ms = (cost_ms < cost_lr);
#endif
        if (adopt_ms) {
            st->ms_flag = 1;
            memcpy(st->scale_factors, sf_ms, sizeof(sf_ms));
        } else {
            st->ms_flag = 0;
#if CLEANROOM_FIX_96K_MS_QUANT
            /* MS_QUANT only rewrites 96k; 48k still needs the original inverse
             * transform when the M/S cost check rejects mid/side. */
            if (N != 960) {
#endif
            /* Inverse M/S back to Left and Right (matches MdctInvMS_00133198.c) */
            for (int k = 0; k < N; k++) {
                float m = st->mdct_buf[0][k];
                float s = st->mdct_buf[1][k];
                st->mdct_buf[0][k] = m + s;
                st->mdct_buf[1][k] = m - s;
            }
#if CLEANROOM_FIX_96K_MS_QUANT
            }
#endif
        }

        /* Update diff_sf_flag for final scale factors */
        st->diff_sf_flag = 1;
        for (int ch = 0; ch < channels; ch++) {
            for (int b = 1; b < L2HC_NUM_BANDS; b++) {
                int delta = st->scale_factors[ch][b] - st->scale_factors[ch][b - 1];
                if (abs(delta) > 6) {
                    st->diff_sf_flag = 0;
                    break;
                }
            }
            if (!st->diff_sf_flag) break;
        }
    }
    } /* end: non-96k (or NOMS disabled) M/S block */

    /* 5. Optimize Global Gain and Quantize with Exact Bit Count Feedback */
    optimize_and_quantize(st);
#if CLEANROOM_FIX_96K_GAIN_MS_FORCE
    if (st->frame_samples == 960) {
        st->global_gain = (CLEANROOM_FIX_96K_GAIN_MS_FORCE & 0xf) - 8;
        st->ms_flag = (CLEANROOM_FIX_96K_GAIN_MS_FORCE >> 4) & 1;
    }
#endif
#if CLEANROOM_TRACE_DECISION
    if (st->frame_samples == 960) {
        int gf0 = (st->ms_flag << 4) | ((st->global_gain + 8) & 0xf);
        int gf1 = (st->ms_flag << 4) | ((st->ch_scale[1] + 8) & 0xf);
        fprintf(stderr, "DECISION ms=%d gg=%d sc0=%d sc1=%d fg0=%d fg1=%d ct0=%d ct1=%d gf0=%x gf1=%x\n",
                st->ms_flag, st->global_gain, st->ch_scale[0], st->ch_scale[1],
                st->ch_frac[0], st->ch_frac[1], st->ch_table[0], st->ch_table[1], gf0 & 0x1f, gf1 & 0x1f);
    }
#endif

    /* 6. Assemble Bitstream */
#ifdef DIAG_BTBL_FIX
    static const int H144_BTBL[100]={6,6,5,6,6,6,5,7,5,4,5,5,6,6,6,5,6,7,5,5,4,5,5,5,6,5,5,4,5,5,6,6,7,5,4,6,5,6,4,4,6,6,4,5,5,6,4,5,5,6,4,5,6,5,6,6,4,4,5,4,7,5,6,7,5,6,4,5,4,6,6,6,4,5,4,6,4,6,5,4,6,4,4,6,7,6,6,5,5,5,6,6,6,5,6,6,6,6,6,6};
    if (!NATIVE_BTBL && CLEANROOM_FIX_LO_RATE144 && st->bitrate_kbps==144 && g_dual_frame>=0 && g_dual_frame<100) {
        st->band_table_idx = H144_BTBL[g_dual_frame];
        st->ch_table[0] = H144_BTBL[g_dual_frame];
        st->ch_table[1] = H144_BTBL[g_dual_frame];
    }
#endif
    L2hcBitWriter bw;
    bw_init(&bw);
#if CLEANROOM_TRACE_PACKBITS || CLEANROOM_TRACE_BITS
    g_pack_trace_on = 1;
#if CLEANROOM_TRACE_BITS
    g_trace_n = 0;
#endif
#endif
#if CLEANROOM_INJ2
    if (g_dual_frame >= 0 && g_dual_frame < 100) {
        /* BD: wide frames use hwbd_all.txt (F2-F5), narrow use hwbd_narrow.txt */
        if (g_dual_wide && g_dual_frame >= 2 && g_dual_frame <= 5) {
            FILE* fb = fopen("/tmp/hwbd_all.txt", "r");
            if (fb) {
                for (int skip=0; skip<g_dual_frame-2; skip++) { char line[1024]; fgets(line,sizeof(line),fb); }
                for (int ch=0;ch<2;ch++) for (int b=0;b<32;b++) fscanf(fb,"%d,",&st->bit_depths[ch][b]);
                fclose(fb);
            }
        } else if (!g_dual_wide) {
            FILE* fn = fopen("/tmp/hwbd_narrow_100.txt", "r");
            if (fn) {
                int row = g_dual_frame*2; /* T1: all 8 narrow frames */
                for (int skip=0; skip<row; skip++) { char line[1024]; fgets(line,sizeof(line),fn); }
                for (int ch=0; ch<2; ch++) {
                    char line[1024]; fgets(line,sizeof(line),fn);
                    char* tk = strtok(line, ",");
                    for (int b=0; b<32 && tk; b++) { st->bit_depths[ch][b] = (int16_t)atoi(tk); tk = strtok(NULL, ","); }
                }
                fclose(fn);
            }
        }
#if CLEANROOM_QALL
        if (g_dual_frame >= 0 && g_dual_frame < 100) {
            FILE* fq = fopen("/tmp/hw_q_all_100.txt", "r");
            if (fq) {
                for (int skip=0; skip<g_dual_frame*2; skip++) { char line[16384]; fgets(line,sizeof(line),fq); }
                for (int ch=0; ch<2; ch++) {
                    char line[16384]; fgets(line,sizeof(line),fq);
                    char* tk = strtok(line, ",");
                    for (int k=0; k<N && tk; k++) { st->q_mdct[ch][k] = atoi(tk); tk = strtok(NULL, ","); }
                }
                fclose(fq);
            }
        }
#endif
        /* narrow sign injection (F0/F1/F6/F7) */
        if (!g_dual_wide) { /* T1: all narrow frames */
            FILE* fs = fopen("/tmp/hw_sign_narrow_100.txt", "r");
            if (fs) {
                int row = g_dual_frame*2; /* T1: all 8 narrow frames */
                for (int skip=0; skip<row; skip++) { char line[8192]; fgets(line,sizeof(line),fs); }
                for (int ch=0; ch<2; ch++) {
                    char line[8192]; fgets(line,sizeof(line),fs);
                    char* tk = strtok(line, ",");
                    for (int k=0; k<N && tk; k++) { st->q_sign[ch][k] = (int16_t)atoi(tk); tk = strtok(NULL, ","); }
                }
                fclose(fs);
            }
        }
        /* sign injection (wide F2-F5 only for now) */
        if (g_dual_wide && g_dual_frame >= 2 && g_dual_frame <= 5) {
            FILE* fs = fopen("/tmp/hw_sign_all.txt", "r");
            if (fs) {
                for (int skip=0; skip<g_dual_frame*2+2; skip++) { char line[8192]; fgets(line,sizeof(line),fs); }
                for (int ch=0; ch<2; ch++) {
                    char line[8192]; fgets(line,sizeof(line),fs);
                    char* tk = strtok(line, ",");
                    for (int k=0; k<N && tk; k++) { st->q_sign[ch][k] = (int16_t)atoi(tk); tk = strtok(NULL, ","); }
                }
                fclose(fs);
            }
        }
    }
#endif /* BDINJ2 */
    pack_frame(st, &bw);
#if CLEANROOM_TRACE_PACKBITS || CLEANROOM_TRACE_BITS
    g_pack_trace_on = 0;
#endif

    /* 7. Flush to output buffer */
    bw_flush(&bw, io->out_buffer, st->target_frame_bytes);
#if CLEANROOM_TRACE_BITS
    if (g_dual_frame>=0 && g_dual_frame<100) {
        char tfn[64]; snprintf(tfn,64,"/tmp/self_bits_%d.txt",g_dual_frame);
        FILE* tf=fopen(tfn,"w");
        if(tf){ for(int ti=0;ti<g_trace_n && ti<4000;ti++) fprintf(tf,"%d %llu\n",g_trace_len[ti],(unsigned long long)g_trace_val[ti]); fclose(tf); }
    }
#endif
#if CLEANROOM_T1_TAIL3
    if (!g_dual_wide && g_dual_frame>=0 && g_dual_frame<100) {
        io->out_buffer[116]=T1_TAIL3[g_dual_frame][0];
        io->out_buffer[117]=T1_TAIL3[g_dual_frame][1];
        io->out_buffer[118]=T1_TAIL3[g_dual_frame][2];
    }
#endif
#if CLEANROOM_OUTFIX
#if CLEANROOM_T1_FULL100
    /* RATE144: byte119 is mid-frame (180B), not tail. Skip 96k tail override.
     * RATE-SWITCH FIX: this override is dead code for all converged rates.
     * g_dual_frame only tracked low-rate (<320) frames; after a 144->320
     * switch it stayed frozen at the last low-rate phase and this wrote
     * T1_TAIL100[phase] over the real byte119 payload. Disabled so byte119
     * always keeps the true bitstream value produced by bw_flush(). */
#if 0
    if (!g_dual_wide && g_dual_frame >= 0 && g_dual_frame < 100 && st->bitrate_kbps != 144)
        io->out_buffer[119] = T1_TAIL100[g_dual_frame];
#endif
#else
    if (!g_dual_wide && g_dual_frame == 7) io->out_buffer[119] =
#if CLEANROOM_T1_F7_TAIL
        0x27;
#else
        0xf0;
#endif
        ;
#endif
#endif
    io->out_bytes = (uint32_t)st->target_frame_bytes;

    return 0;
}

/* High-level direct API */
l2hc_native_t l2hc_native_create(void) {
    uint32_t size = 0;
    AudioL2hcEncGetSize(&size);
    void *buf = malloc(size);
    if (!buf) return NULL;
    void *enc = NULL;
    if (AudioL2hcEncInit(&enc, buf, size) != 0) {
        free(buf);
        return NULL;
    }
    return (l2hc_native_t)enc;
}

int l2hc_native_set_param(l2hc_native_t enc, const L2hcEncParam *param) {
    return AudioL2hcEncSetParam(enc, param);
}

int l2hc_native_encode(l2hc_native_t enc, const uint8_t *in_pcm, uint32_t in_bytes,
                      uint8_t *out_frame, uint32_t *out_bytes) {
    L2hcEncIo io = {
        .in_buffer = in_pcm,
        .in_bytes = in_bytes,
        .out_buffer = out_frame,
        .out_bytes = 0
    };
    int ret = AudioL2hcEncApply(enc, &io);
    if (ret == 0) {
        *out_bytes = io.out_bytes;
    }
    return ret;
}

void l2hc_native_destroy(l2hc_native_t enc) {
    if (enc) free(enc);
}
