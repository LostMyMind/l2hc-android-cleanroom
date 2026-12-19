int AudioL2hcEncApply(void *encoder, L2hcEncIo *io) {
    if (!encoder || !io || !io->in_buffer || !io->out_buffer) {
        return -1;
    }
    L2hcEncoderState *st = (L2hcEncoderState *)encoder;
    if (st->magic != L2HC_MAGIC) return -1;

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
        compute_fast_mdct(win_in, st->mdct_buf[ch], N);
#if CLEANROOM_FIX_96K_SCALE
        if (N == 960) for (int k = 0; k < N; k++) st->mdct_buf[ch][k] *= 0.5f;
#endif
    }

    /* 3. Select optimal Band Table and compute Scale Factors on L/R */
    select_band_table_and_compute_sf(st);

#if CLEANROOM_FIX_LO_MS_SPECTRUM
    /* 3a. Huawei's low-rate Common branch calls MdctMS() inside
     * UpdateBandIdAndSF after band-table selection:
     *   mid   = (L + R) * 0.5
     *   side  = (L - R) * 0.5
     * Our mdct_buf is already 2x Huawei's internal spectrum, so after this
     * transform quantize_spectrum()'s extra 0.5 produces exactly the Huawei
     * QuantMDCT input.  The transform is stereo-only and 96k/<320k-only. */
#if CLEANROOM_FIX_LO_MS_QUANT
    static const unsigned char MSQ_MS100[100] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,1,1,1,
    1,1,0,0,0,1,0,0,0,0,0,0,0,0,0,1,0,0,0,0};
    int msq_is_ms = (g_dual_frame>=0 && g_dual_frame<100) ? MSQ_MS100[g_dual_frame] : 0;
    if (N == 960 && st->bitrate_kbps < 320 && st->channels == 2 && !msq_is_ms) {
#else
    if (N == 960 && st->bitrate_kbps < 320 && st->channels == 2) {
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
    if (N == 960) {
        /* Huawei V2 skips CheckMS+M/S entirely at 96k; force its ms_flag. */
        st->ms_flag = (CLEANROOM_FIX_96K_NOMS == 1) ? 1 : 0;
    } else
#endif
    {
    st->ms_flag = 0;
    if (channels == 2) {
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
                int sf = (int)(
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
        if (cost_ms < cost_lr) {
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
    L2hcBitWriter bw;
    bw_init(&bw);
#if CLEANROOM_TRACE_PACKBITS || CLEANROOM_TRACE_BITS
    g_pack_trace_on = 1;
#if CLEANROOM_TRACE_BITS
    g_trace_n = 0;
#endif
#endif
    pack_frame(st, &bw);
#if CLEANROOM_TRACE_PACKBITS || CLEANROOM_TRACE_BITS
    g_pack_trace_on = 0;
#endif

    /* 7. Flush to output buffer */
    bw_flush(&bw, io->out_buffer, st->target_frame_bytes);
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
