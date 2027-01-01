/*
 * Native Huawei L2HC (Low-Latency High-Definition Codec) Audio Encoder
 * Clean-room implementation in C reverse-engineered via Ghidra.
 *
 * SPDX-License-Identifier: MIT
 */

#include "l2hc_native.h"
#include "l2hc_tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#if CLEANROOM_FIX_96K_INCLUDE_SIG1_SMOOTH
#include "hw_smooth_ch1.h"
#endif

/* Bit-exact Huawei FFT-MDCT for N==960 (default 0; attack-build only).
 * Supplies hw_mdct960() with an embedded MDCT_TWIDDLE_960 table. Must build
 * with -ffp-contract=off so the double accumulators are not FMA-fused. */
#ifndef CLEANROOM_FIX_96K_MDCT_FFT
#define CLEANROOM_FIX_96K_MDCT_FFT 0
#endif
/* Output mode: 0 = fft_out/sqrt(480) to match clean cos-mdct (2/N) scaling;
 * 1 = fft_out*s20 (s20=1/sqrt(1920)) = Huawei quant spec directly. */
#ifndef CLEANROOM_FIX_96K_MDCT_FFT_MODE
#define CLEANROOM_FIX_96K_MDCT_FFT_MODE 0
#endif
/* Fine tweak of the MODE0 scale (parts-per-million, default 0 = exact 1/sqrt480).
 * Used to scan for Huawei's exact s20 float rounding at quantization boundaries. */
#ifndef CLEANROOM_FIX_96K_MDCT_FFT_TWEAK_PPM
#define CLEANROOM_FIX_96K_MDCT_FFT_TWEAK_PPM 0
#endif
/* MODE 10: fft_out * (float)(2/sqrt(1920)) single float mult (Huawei spec*2). */
#define L2HC_FFTMDCT_MODE10 10
#if CLEANROOM_FIX_96K_MDCT_FFT
#include "hw_mdct960.h"
#if CLEANROOM_FIX_48K_HW_MDCT_FFT
#include "hw_mdct480.h"
#endif
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const unsigned char l2hc_version_block[96] = {
    0x4c,0x32,0x48,0x43,0x32,0x2e,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x67,0x63,0x63,0x20,0x39,0x2e,0x33,0x2e,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};

/* --- Architecture refactor (dev): layered physical split. ---
 * Fragments are #included in original order; this translation unit is
 * byte-equivalent to the pre-split single file. See tools/refactor/.
 */
#include "l2hc_layer0_config.inc"
#include "l2hc_layer1_bitwriter.inc"
#if CLEANROOM_FIX_LO_DECISION_V2
#include "l2hc_lowrate_decision.inc"
#endif
#include "l2hc_layer2_api.inc"
#include "l2hc_layer3_psy_quant.inc"
#include "l2hc_layer4_pack.inc"
#include "l2hc_layer5_apply.inc"
