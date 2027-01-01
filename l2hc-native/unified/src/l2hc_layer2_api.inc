#define L2HC_ENC_ABI_STATE_SIZE 91688u

static void l2hc_enc_apply_param_fields(L2hcEncoderState *st, uint32_t sample_rate,
                                        int bps, int channels, int frame_samples,
                                        int bitrate_kbps) {
    st->sample_rate = sample_rate;
    st->bps = (int16_t)bps;
    st->channels = (int16_t)channels;
    st->frame_samples = (int16_t)frame_samples;
    st->bitrate_kbps = (int16_t)bitrate_kbps;

    int frame_ms = 10;
    if (st->sample_rate > 0 && st->frame_samples > 0) {
        frame_ms = (int)((st->frame_samples * 1000 + (st->sample_rate / 2)) / st->sample_rate);
    }
    if (frame_ms < 5) frame_ms = 5;

    st->target_frame_bytes = (st->bitrate_kbps * frame_ms) / 8;
    st->target_frame_bits = st->target_frame_bytes * 8;
#if CLEANROOM_FIX_SR_EXACT_FRAMEBYTES
    if (st->sample_rate == 44100 || st->sample_rate == 88200) {
        /* Huawei exact frame duration, integer floor to avoid FP drift:
         * bytes = floor(bitrate_kbps * 1000 * frame_samples / (8 * sample_rate)). */
        long long num = (long long)st->bitrate_kbps * 1000LL * st->frame_samples;
        long long den = 8LL * st->sample_rate;
        st->target_frame_bytes = (int)(num / den);
        /* Both 88200/N960 and 44100/N480 use the exact frame byte budget * 8
         * (3480 @320k). Huawei's internal gain-search goal is 3473 bits; self's
         * rough/exact bit counters include 7 extra header bits, so 3480 is the
         * exact matching threshold. */
        st->target_frame_bits = st->target_frame_bytes * 8;
    }
#endif
#if CLEANROOM_FIX_96K_JOINT && !CLEANROOM_FIX_96K_JOINT_REALBITS
#if CLEANROOM_FIX_96K_MULTIRATE
    if (st->frame_samples == 960) st->target_frame_bits = st->bitrate_kbps * frame_ms;
#else
    if (st->frame_samples == 960) st->target_frame_bits = CLEANROOM_FIX_96K_TARGETBITS;
#endif
#endif

    if (st->frame_samples >= 960) {
        st->window = MDCT_HRA_WINDOW_960_10MS;
    } else if (st->frame_samples == 480) {
        if (st->sample_rate >= 88200) {
            st->window = MDCT_HRA_WINDOW_960_5MS;
        } else {
            st->window = MDCT_HRA_WINDOW_480_10MS;
        }
    } else if (st->frame_samples == 240) {
        st->window = MDCT_HRA_WINDOW_480_5MS;
    } else {
        st->window = MDCT_HRA_WINDOW_480_10MS;
    }
}

int AudioL2hcEncGetVersion(void *out) {
    if (!out) return -41;
    if (((uintptr_t)out & 3u) != 0) return -42;
    memcpy(out, l2hc_version_block, sizeof(l2hc_version_block));
    return 0;
}

int AudioL2hcEncGetSize(uint32_t *size) {
    if (!size) return -1;
    if (((uintptr_t)size & 3u) != 0) return -2;
    *size = L2HC_ENC_ABI_STATE_SIZE;
    return 0;
}

int AudioL2hcEncInit(void **encoder, void *buffer, uint32_t size) {
    if (!encoder) return -3;
    if (((uintptr_t)encoder & 3u) != 0) return -5;
    if (!buffer) return -4;
    if (size < L2HC_ENC_ABI_STATE_SIZE) return -6;

    /* Vendor AudioL2hcEncInit rounds the supplied state buffer up to 8 bytes. */
    L2hcEncoderState *st = (L2hcEncoderState *)(((uintptr_t)buffer + 7u) & ~(uintptr_t)7u);
    memset(st, 0, sizeof(L2hcEncoderState));
    st->magic = L2HC_MAGIC;
    st->guard_magic = L2HC_GUARD_MAGIC;
    l2hc_enc_apply_param_fields(st, 96000, 24, 2, 960, 500);

    *encoder = st;
    return 0;
}

int AudioL2hcEncSetParam(void *encoder, const L2hcEncParam *param) {
    if (!encoder) return -7;
    if (((uintptr_t)encoder & 7u) != 0) return -8;
    L2hcEncoderState *st = (L2hcEncoderState *)encoder;
    if (st->magic != L2HC_MAGIC) return -11;
    if (st->guard_magic != L2HC_GUARD_MAGIC) return -12;
    if (!param) return -9;
    if (((uintptr_t)param & 7u) != 0) return -10;

    /* Huawei CheckEncParam@0x19100 validation order / return codes.
     * Match its rejection behavior before mutating encoder state:
     * rate -13, bps -14, channels -15, frame_samples -16, bitrate -17.
     * Legal frame size is tied to rate (44.1/48k -> 480, 88.2/96k -> 960).
     * Bitrate range is [48*channels, 498*channels] kbps, which rejects
     * mono 640/960 (max 498 for 1ch) while allowing all stereo <= 996. */
    const int ch = param->channels;
    if (param->sample_rate != 44100 && param->sample_rate != 48000 &&
        param->sample_rate != 88200 && param->sample_rate != 96000) {
        return -13;
    }
    if (param->bps != 16 && param->bps != 24 && param->bps != 32) {
        return -14;
    }
    if (ch != 1 && ch != 2) {
        return -15;
    }
    if (param->sample_rate == 44100 || param->sample_rate == 48000) {
        if (param->frame_samples != 480) return -16;
    } else {
        if (param->frame_samples != 960) return -16;
    }
    if (param->bitrate_kbps < 48 * ch || param->bitrate_kbps > 498 * ch) {
        return -17;
    }

    l2hc_enc_apply_param_fields(st, param->sample_rate, param->bps,
                                param->channels, param->frame_samples,
                                param->bitrate_kbps);
    return 0;
}

int AudioL2hcEncGetParam(void *encoder, L2hcEncParam *param) {
    if (!encoder) return -18;
    if (((uintptr_t)encoder & 7u) != 0) return -19;
    L2hcEncoderState *st = (L2hcEncoderState *)encoder;
    if (st->magic != L2HC_MAGIC) return -22;
    if (st->guard_magic != L2HC_GUARD_MAGIC) return -23;
    if (!param) return -20;
    if (((uintptr_t)param & 7u) != 0) return -21;

    param->sample_rate = st->sample_rate;
    param->bps = st->bps;
    param->channels = st->channels;
    param->frame_samples = st->frame_samples;
    param->bitrate_kbps = st->bitrate_kbps;
    return 0;
}
#ifndef CLEANROOM_FIX_LO_BANDTAB
#define CLEANROOM_FIX_LO_BANDTAB 0
#endif

static inline const int16_t *get_active_band_table(const L2hcEncoderState *st) {
#if CLEANROOM_FIX_LO_BANDTAB
    if (st->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
        return &BAND_480_LOW_BR[st->band_table_idx * 33];
#endif
    if (st->frame_samples == 480) {
        return &BAND_480[st->band_table_idx * 33];
    } else if (st->frame_samples == 960) {
        return &BAND_960[st->band_table_idx * 33];
    } else if (st->frame_samples == 240) {
        return &BAND_240[st->band_table_idx * 33];
    } else if (st->frame_samples == 120) {
        return &BAND_120[st->band_table_idx * 33];
    }
    return &BAND_480[0];
}

/*
 * Dynamic Band Table Selection and Scale Factor Computation.
 * Matches UpdateBandIdAndSF_0013c254.c and UpdateBandIdAndSFGetTotalScale_0013c094.c:
 *   Evaluates tables 0..7 to find the table that minimizes total scale factor cost.
 *   For 48kHz full-band stereo, selects Table 4 (full 480 bins, 32 balanced bands).
 *   Range: [-8, 23]
 */
