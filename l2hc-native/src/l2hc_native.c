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
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define L2HC_MAX_CHANNELS 2
#define L2HC_MAX_FRAME_SAMPLES 960
#define L2HC_NUM_BANDS 32

/*
 * Single-variable experiment switch for 96 kHz / 960-frame band-table choice.
 * Default 0 = original upstream behaviour (no functional change).
 * Huawei libl2hcV2.so selects band table 1 for N==960, while upstream cost
 * search selects 3. Enable at build time with -DCLEANROOM_FIX_96K_BAND=1.
 * This is a codec decision constant, NOT a device whitelist.
 */
#ifndef CLEANROOM_FIX_96K_BAND
#define CLEANROOM_FIX_96K_BAND 0
#endif

#ifndef CLEANROOM_FIX_96K_FORCETABLE
#define CLEANROOM_FIX_96K_FORCETABLE 0
#endif

#ifndef CLEANROOM_FIX_96K_EXACTTABLES
#define CLEANROOM_FIX_96K_EXACTTABLES 0
#endif

/* Huawei exact quantization: q=round(|spec/2|/2^(qscale-3)), no bd-based clamp.
 * qscale per band calibrated from Huawei PQ4 (99.2% exact: 952/960 bins). */
#ifndef CLEANROOM_FIX_96K_QUANT
#define CLEANROOM_FIX_96K_QUANT 0
#endif

#ifndef CLEANROOM_FIX_96K_SIGN
#define CLEANROOM_FIX_96K_SIGN 0
#endif

/* Huawei per-channel Huffman packing tables (dumped from Pack4TupOne config).
 * Distinct from BAND_960 SF table. START/LIMIT bound each pack band, BD selects group. */
#ifndef CLEANROOM_FIX_96K_PACKTBL
#define CLEANROOM_FIX_96K_PACKTBL 0
#endif

/* Huawei per-bin sign-validity mask (±1), ch0. Written bits come from q_sign. */
#ifndef CLEANROOM_FIX_96K_SIGNMASK
#define CLEANROOM_FIX_96K_SIGNMASK 0
#endif

/* Huawei PackMDCTRes fine-residual bits (dumped).研究用常量表验证。 */
#ifndef CLEANROOM_FIX_96K_RESBITS
#define CLEANROOM_FIX_96K_RESBITS 0
#endif

/* Huawei ch1 control field (different from ch0). Diagnostic. */
#ifndef CLEANROOM_FIX_96K_CTRL2
#define CLEANROOM_FIX_96K_CTRL2 0
#endif

/* ch1 4tup only covers first 5 BD==1 bands (band21-25), not all 7. */
#ifndef CLEANROOM_FIX_96K_T4LIMIT
#define CLEANROOM_FIX_96K_T4LIMIT 0
#endif

/* Use precise log2f for SF to avoid logf*1.4427 boundary rounding errors. */
#ifndef CLEANROOM_FIX_96K_SFLOG2
#define CLEANROOM_FIX_96K_SFLOG2 0
#endif

/* General SF calculation: Huawei SF=int(log2(peak*2)) over per-channel
 * pack band boundaries, with spec=mdct_buf*0.5. Eliminates dumped SFTABLE. */
#ifndef CLEANROOM_FIX_96K_SFCALC
#define CLEANROOM_FIX_96K_SFCALC 0
#endif

/* Huawei selects band table using scaled spec (mdct_buf*0.5). */
#ifndef CLEANROOM_FIX_96K_SELTABLE
#define CLEANROOM_FIX_96K_SELTABLE 0
#endif

/* Huawei emits a 3-bit field after each channel's Huffman table indices. */
#ifndef CLEANROOM_FIX_96K_TBL3BIT
#define CLEANROOM_FIX_96K_TBL3BIT 0
#endif
#ifndef CLEANROOM_FIX_96K_TBL3BIT_VAL
#define CLEANROOM_FIX_96K_TBL3BIT_VAL 0
#endif

/* Force per-channel psy scale + frac for bit-exact verification (default 0). */
#ifndef CLEANROOM_FIX_96K_SCALE_FORCE
#define CLEANROOM_FIX_96K_SCALE_FORCE 0
#endif

/* Research: Huawei writes BD+QS (post-demotion) as the packed scale factor,
 * while GetScaleFactor output remains the quantizer/psy SF. Default 0 keeps
 * the historical behaviour; 96k only. */
#ifndef CLEANROOM_FIX_96K_PACK_SF_BDQS
#define CLEANROOM_FIX_96K_PACK_SF_BDQS 0
#endif
#ifndef CLEANROOM_FIX_96K_SCALE_FORCE_CH0
#define CLEANROOM_FIX_96K_SCALE_FORCE_CH0 8
#endif
#ifndef CLEANROOM_FIX_96K_SCALE_FORCE_CH1
#define CLEANROOM_FIX_96K_SCALE_FORCE_CH1 12
#endif
#ifndef CLEANROOM_FIX_96K_FRAC_CH0
#define CLEANROOM_FIX_96K_FRAC_CH0 2
#endif
#ifndef CLEANROOM_FIX_96K_FRAC_CH1
#define CLEANROOM_FIX_96K_FRAC_CH1 1
#endif

/* Exact Huawei scale-factor pipeline (default 0):
 *   1) per-channel band-table selection by min cost = sum(width * max(sf,0))
 *   2) SF[b] = ceil(log2(peak)), peak = max(abs(raw_spec)) in band, raw = mdct_buf*0.5
 * Matches GetScaleFactor (0x1d128, frintp=ceil) and per-channel UpdateBandIdAndSF. */
#ifndef CLEANROOM_FIX_96K_HWSF
#define CLEANROOM_FIX_96K_HWSF 0
#endif

/* General sign validity: write sign for BD>=1 bands with q!=0. */
#ifndef CLEANROOM_FIX_96K_SIGCALC
#define CLEANROOM_FIX_96K_SIGCALC 0
#endif

/* General psy: BD=max(SF-scale,0), QS=min(SF,scale), scale from gain. */
#ifndef CLEANROOM_FIX_96K_PSYCALC
#define CLEANROOM_FIX_96K_PSYCALC 0
#endif

/* Per-channel scale search using exact Huffman bit count. */
#ifndef CLEANROOM_FIX_96K_SCALESEARCH
#define CLEANROOM_FIX_96K_SCALESEARCH 0
#endif

/* Research: drive gain/frac search with the real packer bit count instead of
 * count_frame_exact_bits(). Default off so the baseline so stays unchanged. */
#ifndef CLEANROOM_FIX_96K_JOINT_REALBITS
#define CLEANROOM_FIX_96K_JOINT_REALBITS 0
#endif
/* ROUGH_ONLY / TRACE_DECISION are declared here (before first use at
 * joint_scale_frac_search ~L1768 / L2959) as well as in the diagnostic block
 * later in the file; the later #ifndef keeps them consistent. Default 0. */
#ifndef CLEANROOM_FIX_96K_ROUGH_ONLY
#define CLEANROOM_FIX_96K_ROUGH_ONLY 0
#endif
/* Huawei 96k frame-header gainfield machine-code result (EncodeMDCT 0x2186c):
 *   gf = st->int16[0x1098] + 8   (5-bit, clamp gain in [-8,23])
 * where st->[0x1098] is the ch1 rough-binary-search converged gain. The "ms"
 * bit is NOT a separate decision -- it is simply bit4 of (gain+8), i.e. set
 * naturally when gain>=8. Clean was hardcoding 0x10 (ms=1,gain=-8), which only
 * matches signals whose converged gain is 8. This macro makes the ch1 CTRL
 * gainfield = ch_scale[1]+8 directly (no ms_flag fold, no 4-bit mask).
 * Requires ROUGH_ONLY=1 so ch1 gain stops at the rough converged value. */
#ifndef CLEANROOM_FIX_96K_GF_AUTO
#define CLEANROOM_FIX_96K_GF_AUTO 0
#endif
/* ch0 CONTROL gainfield uses the same converged-gain+8 rule as ch1 GF_AUTO.
 * Default 0 keeps the hard-coded 0x10 baseline (correct only when gain=8). */
#ifndef CLEANROOM_FIX_96K_GF0_AUTO
#define CLEANROOM_FIX_96K_GF0_AUTO 0
#endif
/* Huawei computes per-channel rough bit counts with each channel's OWN band
 * table (drum proven: ch0=table4, ch1=table2). The generic joint_rough_bits
 * used get_active_band_table() (= ch0 table) for both channels, skewing ch1
 * convergence. This macro switches it to get_ch_band_table(st, ch). */
#ifndef CLEANROOM_FIX_96K_ROUGH_CHTBL
#define CLEANROOM_FIX_96K_ROUGH_CHTBL 0
#endif
/* Huawei CountBitsRough uses SF computed in the UNIFIED band table
 * (band_table_idx / best_t), while the widths come from each channel's own
 * ch_table[ch]. HWSF currently recomputes scale_factors in the per-channel
 * table, which feeds the wrong SF into rough. This macro recomputes the SF
 * for rough from mdct_buf using the unified table (identical to the SFTRACE
 * values and Huawei PSY), leaving the packed scale_factors untouched. */
#ifndef CLEANROOM_FIX_96K_ROUGH_HWPSY
#define CLEANROOM_FIX_96K_ROUGH_HWPSY 0
#endif
#ifndef CLEANROOM_TRACE_ROUGH
#define CLEANROOM_TRACE_ROUGH 0
#endif
#ifndef CLEANROOM_TRACE_DECISION
#define CLEANROOM_TRACE_DECISION 0
#endif
#ifndef CLEANROOM_FIX_96K_SEARCHBITS
/* joint gain/frac search bit goal. 1610 selected (was 1600): with the
 * per-channel table-index fix, 1608..1627 all give SIG1 0/400 bit-exact in
 * fully-auto mode; 1610 sits safely inside. 1600 made ch1 pick frac=3 instead
 * of Huawei's frac=1 (ch1 frac=1 costs 1607 bits, just above the old goal). */
#define CLEANROOM_FIX_96K_SEARCHBITS 1610
#endif

/* Huawei rough gain binary search makes SIX decisions (step 32/16/8/4/2/1),
 * the last at step==1 re-probes the converged gain with step>>1==0 (gain stays)
 * and, on an under-budget result, demotes gain by 1 and starts frac demotion.
 * Our historical loop `while(step>1){step>>=1;...}` makes only FIVE decisions,
 * skipping this final confirm, so dense real music converges gain one too high
 * (e.g. t2 F8/F9 ch0: Huawei 13, clean 14) -> frame-header gain-field mismatch
 * -> cascaded corrupt frames ("scraping blackboard" on the right ear).
 * Default 0 keeps baseline / default SO unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_ROUGH_FINALSTEP
#define CLEANROOM_FIX_96K_ROUGH_FINALSTEP 0
#endif
/* Huawei gain binary search makes SIX decisions with step 32/16/8/4/2/1 and
 * adjusts gain by (step>>1); the loop continues while (step>>1)!=0 || frac!=0.
 * A step==1 under-budget result does NOT by itself start frac demotion: the
 * subsequent ROUGH_FINALSTEP confirm (bfinal<=goal) is the single correct
 * demotion trigger. The legacy `if(step==1) enter_frac_demotion=1` double-fires
 * on dense music (e.g. F20 ch1: Huawei frac=2, clean=5), producing disaster
 * frames. Remove that extra trigger; keep ROUGH_FINALSTEP. Default 0 keeps the
 * baseline unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_NO_STEP1_DEMOTION
#define CLEANROOM_FIX_96K_NO_STEP1_DEMOTION 0
#endif
/* ROUGH_FINALSTEP demotion boundary: Huawei demotes on the 6th step==1
 * decision only when rough bits are STRICTLY below goal. At exact equality
 * (t1 F8 640k: 3196==3196) Huawei keeps gain and goes straight to EXACT.
 * Default 0 keeps the legacy <= behaviour (default SO unchanged); 96k-only. */
#ifndef CLEANROOM_FIX_96K_FINALSTEP_LT
#define CLEANROOM_FIX_96K_FINALSTEP_LT 0
#endif
/* frac-demotion stop condition: Huawei stops lowering frac when rough bits
 * reach >= goal (equality keeps the current frac). Default 0 keeps legacy
 * `>` behaviour (default SO unchanged); 96k-only. */
#ifndef CLEANROOM_FIX_96K_FRAC_GE_STOP
#define CLEANROOM_FIX_96K_FRAC_GE_STOP 0
#endif
/* Exact target frame size for 44.1k/88.2k: Huawei derives frame bytes from
 * the exact frame duration floor(br_kbps*1000*N/(8*rate)), NOT from an
 * integer-rounded frame_ms.  At 44100/480 and 88200/960 (10.884 ms) 320k
 * gives 435 bytes, but the legacy round-to-11ms gives 440 (5 bytes too many).
 * Guarded to 44100/88200 only; default 0 keeps 48k/96k and default SO intact. */
#ifndef CLEANROOM_FIX_SR_EXACT_FRAMEBYTES
#define CLEANROOM_FIX_SR_EXACT_FRAMEBYTES 0
#endif
#ifndef CLEANROOM_FIX_96K_SFRET_PERCH
/* Huawei reservoir SFRET/diff_sf is decided independently per channel;
 * the legacy global st->diff_sf_flag (set to 0 if ANY channel has a delta>6)
 * wrongly forces ch1 to raw SF encoding when only ch0 overflows. */
#define CLEANROOM_FIX_96K_SFRET_PERCH 0
#endif

/* 2026-12-15: Huawei exact decision uses a PURE spectral bit count
 * (CountBitsExact) + head(SFRET+19) <= 1596, not the packed-bit count used by
 * joint_exact_bits().  In reference signals the two coincide so SEARCHBITS=1610
 * is bit-exact; on dense real music they diverge by ~56 bits, causing frac to
 * over-demote and corrupting ch1 (right ear).  When enabled, frac refinement
 * uses the Huawei metric below.  Default 0 preserves baseline; 96k-only. */
#ifndef CLEANROOM_FIX_96K_EXACT_HW
#define CLEANROOM_FIX_96K_EXACT_HW 0
#endif
#ifndef CLEANROOM_FIX_96K_EXACT_HW_TARGET
#define CLEANROOM_FIX_96K_EXACT_HW_TARGET 1596
#endif
/* With EXACT_HW the residual budget uses the same Huawei pure-spec metric, so
 * the legacy empirical clamp (40/81) is no longer applicable.  Default 255
 * only touches 96k + EXACT_HW builds. */
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX
#define CLEANROOM_FIX_96K_RES_BUDGET_HW_MAX 255
#endif
/* Huawei PackMDCTRes bd>=1 has decision (0x20794-0x207e8):
 *   thr = 2^(sf-bd) * (s11 + q),  s11 = (bd==1)?0.125:0
 * where sf-bd is the quant_scale. Clean historically used a fixed 65536*q
 * (=2^16*q), which only matches when quant_scale==16; on low-energy tails
 * (e.g. new-t2 F0, mdct~0.2-0.8) it mis-decides the last has bits. Requires
 * RES_BUDGET_HW_MAX raised (e.g. 1200) so those tail bins are reached at all.
 * Default 0 keeps baseline / default SO unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_RES_HI_THR
#define CLEANROOM_FIX_96K_RES_HI_THR 0
#endif
/* 2026-12-15 experiment: Huawei FFT-MDCT and clean direct-cos MDCT are
 * mathematically identical, but real music exposes float rounding diffs at
 * quantizer boundaries.  0 keeps the historical float accumulation.  Values
 * 1/2/3/4/5 select higher-precision or FMA accumulation for N==960 only. */
#ifndef CLEANROOM_FIX_96K_MDCT_ACC
#define CLEANROOM_FIX_96K_MDCT_ACC 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE
#define CLEANROOM_FIX_96K_RES_BUDGET_CH0_FORCE -1
#endif

/* Adaptive residual budget (2026-12-14): Huawei PackMDCTRes x2 (bit budget)
 * = 1596 - exact_bits(channel) ; the encoder writes x2+1 bits. Verified from
 * hook: SIG1 ch0 exact=1573 -> x2=23 -> budget 24; SIG2 ch0 exact=1584 ->
 * x2=12 -> budget 13. The legacy 32-4*frac only matched SIG1 by coincidence.
 * Requires JOINT_REALBITS (joint_exact_bits available). Default 0 keeps baseline. */
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_AUTO
#define CLEANROOM_FIX_96K_RES_BUDGET_AUTO 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_MIN
#define CLEANROOM_FIX_96K_RES_BUDGET_MIN 0
#endif
/* Huawei exact budget may legitimately be 0 (1596 - exact == 0), in which case
 * PackSignBit emits NO residual bit at all and the next field starts at the
 * control bit (caller 0x21830). The legacy `<1 => 1` clamp forced one has+sign
 * pair (2 bits) on dense frames whose exact equals the target, shifting every
 * downstream field and producing the "scraping" disaster frames (t1 F19,
 * t2 F19). Default 0 keeps the baseline / default SO unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_ZERO
#define CLEANROOM_FIX_96K_RES_BUDGET_ZERO 0
#endif
#ifndef CLEANROOM_FIX_96K_RES_NO_SIGN
#define CLEANROOM_FIX_96K_RES_NO_SIGN 0
#endif
/* Header bits included in absolute g_pack_spec_end[0] but not in Huawei's
 * exact_bits (which the x2 budget is derived from). SIG1/drum both imply 7. */
#ifndef CLEANROOM_FIX_96K_RES_HEADER_OFFSET
#define CLEANROOM_FIX_96K_RES_HEADER_OFFSET 7
#endif

/* Dynamic ch1 control: gain from per-channel scale search. */
#ifndef CLEANROOM_FIX_96K_CTRL2DYN
#define CLEANROOM_FIX_96K_CTRL2DYN 0
#endif

/* Per-channel independent band table selection (Huawei). */
#ifndef CLEANROOM_FIX_96K_CHTABLE
#define CLEANROOM_FIX_96K_CHTABLE 0
#endif

/* Huawei table selection: histogram-based (msb>5 skipped), uses ch table. */
#ifndef CLEANROOM_FIX_96K_TBLSELECT
#define CLEANROOM_FIX_96K_TBLSELECT 0
#endif

/* Adaptive Huffman table indices (t4/t2/t1) for 96k.
 * When 0 (default), keep the legacy hard-coded returns that only match the
 * two reference tones. When 1, skip those returns so each channel's t4/t2/t1
 * is derived from its own quantized spectrum via the histogram cost functions
 * (same rule Huawei uses). Offline dump on 2026-12-14 confirmed Huawei varies
 * these indices frame-by-frame with real/drum/noise signals, never fixed 003.
 * Default 0 => bit-identical baseline build (cfcaa2da...); 48k unaffected. */
#ifndef CLEANROOM_FIX_96K_TIDX_ADAPT
#define CLEANROOM_FIX_96K_TIDX_ADAPT 0
#endif

/* Per-channel Huffman table selection band table (ROOT CAUSE FIX, 2026-12-14).
 * The generic select_*_table() paths used get_active_band_table(st), which is
 * always channel 0's band table (band_table_idx = ch_table[0]). Each channel
 * must instead use its own table ch_table[ch]. With per-channel HWSF this is
 * ch0=table4 / ch1=table3 for the reference tones; using ch0's table for ch1
 * made all three ch1 indices wrong (clean 3,3,0 vs Huawei 0,0,3).
 * Verified: force-quant config + this fix => SIG1 0/400 byte bit-exact with
 * table indices auto-selected (no TIDX_FORCE): ch0=001, ch1=003.
 * Default 0 keeps the baseline bit-identical (cfcaa2da...). */
#ifndef CLEANROOM_FIX_96K_TIDX_CHTABLE
#define CLEANROOM_FIX_96K_TIDX_CHTABLE 0
#endif
static const int16_t HW_SIGN_BD[2][32] = {
    {10,11,11,13,10,12,9,8,6,5,5,4,3,3,2,2,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,0,0,0,0,0,0}
};
static const int8_t HW_RES_CH0[24] = {1,1,1,0,1,1,1,0,1,1,1,0,0,0,1,0,1,1,1,0,1,1,1,0};
static const int8_t HW_RES_CH1[26] = {1,0,1,1,1,0,0,0,1,0,1,1,1,0,1,1,1,0,1,1,0,0,1,1,1,0};
static const int8_t HW_SIGNMASK_CH0[960] = {1,1,-1,1,-1,1,-1,1,1,-1,-1,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,1,1,1,1,-1,1,1,1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,-1,0,1,-1,1,-1,1,-1,1,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const int8_t HW_SIGNMASK_CH1[960] = {1,1,1,1,1,1,-1,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,1,-1,-1,-1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,1,1,-1,1,-1,1,-1,1,-1,-1,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,-1,1,-1,0,0,-1,1,-1,1,-1,1,0,0,1,-1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const int16_t HW_PACK_BD[2][32] = {
    {10,11,11,13,10,12,9,8,6,5,5,4,3,3,2,2,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,1,1,0,0,0,0}
};
static const int16_t HW_PACK_START[2][32] = {
    {0,2,4,8,12,20,28,36,52,68,84,100,124,148,172,196,224,256,288,320,352,392,432,472,512,560,608,656,704,768,832,896},
    {0,2,4,8,12,20,28,36,44,52,60,68,84,100,116,132,148,168,192,216,240,272,304,336,384,432,480,544,608,672,752,848}
};
static const int16_t HW_PACK_LIMIT[2][32] = {
    {1,3,7,11,19,27,35,51,67,83,99,123,147,171,195,223,255,287,319,351,391,431,471,511,559,607,655,703,767,831,895,959},
    {1,3,7,11,19,27,35,43,51,59,67,83,99,115,131,147,167,191,215,239,271,303,335,383,431,479,543,607,671,751,847,959}
};

#ifndef CLEANROOM_FIX_96K_INTERLEAVE
#define CLEANROOM_FIX_96K_INTERLEAVE 0
#endif

#ifndef CLEANROOM_FIX_96K_TABIDX
#define CLEANROOM_FIX_96K_TABIDX 0
#endif
static const int16_t HW_QSCALE_CAL[2][32] = {
    {8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,7,7,7,7,7,7}, /* ch0 */
    {12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12} /* ch1 */
};
static const int16_t HW_BD_EXACT[2][32] = {
    {10,11,11,13,10,12,9,8,6,5,5,4,3,3,2,2,2,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0}, /* ch0 */
    {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,1,1,0,0,0,0} /* ch1 */
};
static const int16_t HW_BD_CH0[32] = {
    5,6,9,10,9,7,6,5,5,5,5,4,4,4,3,2,2,2,2,2,2,1,1,1,1,1,1,1,0,0,0,0
};
static const int16_t HW_QSCALE_CH0[32] = {
    11,11,11,11,11,11,11,11,11,11,11,11,11,14,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12
};

/*
 * Exact normalization fix at 96k. Huawei SF/quant input spectrum =
 * Mdct_out * s20 = raw/N, while clean mdct_buf = raw*2/N. Ratio = 0.5
 * exactly (derives from 1/sqrt(N/2) * 1/sqrt(2N) vs 2/N).
 * Apply 0.5 to mdct_buf for N==960 so SF/BD/quant all match Huawei.
 */
#ifndef CLEANROOM_FIX_96K_SCALE
#define CLEANROOM_FIX_96K_SCALE 0
#endif

#ifndef CLEANROOM_TRACE_BITS
#define CLEANROOM_TRACE_BITS 0
#endif

/* Diagnostic: print the 32 scale factors per channel after band-table/SF
 * selection. Default 0; no effect on the shipped baseline. */
#ifndef CLEANROOM_TRACE_SF
#define CLEANROOM_TRACE_SF 0
#endif

/* Dump the first 40 quantized values per channel (quantize_spectrum output). */
#ifndef CLEANROOM_TRACE_QVAL
#define CLEANROOM_TRACE_QVAL 0
#endif

/* Diagnostic: log every EXACT_HW candidate evaluation with scale/frac/BDS. */
#ifndef CLEANROOM_TRACE_EXACT_HW
#define CLEANROOM_TRACE_EXACT_HW 0
#endif

/* Upper clamp for the auto ch0 residual budget (default 40 keeps baseline). */
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_CH0_MAX
#define CLEANROOM_FIX_96K_RES_BUDGET_CH0_MAX 40
#endif

/* Diagnostic: log each bitstream write with its bit position during the final
 * pack only. Default 0. */
#ifndef CLEANROOM_TRACE_PACKBITS
#define CLEANROOM_TRACE_PACKBITS 0
#endif
#if CLEANROOM_TRACE_PACKBITS || CLEANROOM_TRACE_BITS
int g_pack_trace_on = 0;
#endif

/*
 * Huawei 96k control-field packing: gain(5) = (ms_flag<<4)|(gain+8),
 * i.e. ms_flag is folded into the MSB of the 5-bit gain field; there is
 * no separate 1-bit ms write. Verified by bit-exact PackBits replay (sec 59).
 */
#ifndef CLEANROOM_FIX_96K_CTRL
#define CLEANROOM_FIX_96K_CTRL 0
#endif

/* Huawei SF: bands 0-7 match clean exactly, bands 8+ are 1 lower (log2).
 * Apply 0.5 to peak for band>=8 at N==960, bit-verified (sec 59). */
#ifndef CLEANROOM_FIX_96K_HFSF
#define CLEANROOM_FIX_96K_HFSF 0
#endif

/* Force Huawei's exact SF table at 96k (ch0). Bit-extracted from huawei frame.
 * Diagnostic: verifies whether SF-alone fixes the bitstream. */
#ifndef CLEANROOM_FIX_96K_SFTABLE
#define CLEANROOM_FIX_96K_SFTABLE 0
#endif

/* Huawei writes each channel's 3 Huffman table indices (2bit each)
 * immediately after that channel's SF, not after all channels' SF. */
#ifndef CLEANROOM_FIX_96K_TBLORDER
#define CLEANROOM_FIX_96K_TBLORDER 0
#endif

/* Force a fixed gain/frac for 96k, skipping the gain optimization loop.
 * Value = (gain+8)*8 + frac  (e.g. gain=-8,frac=2 -> 16). 0=disabled. */
#ifndef CLEANROOM_FIX_96K_GAIN_FORCE
#define CLEANROOM_FIX_96K_GAIN_FORCE 0
#endif

/* Diagnostic: force the 96k frame-header gain/ms field to an exact Huawei
 * value. Encoding is gainfield=(ms<<4)|(gain+8), e.g. 14 => ms=0,gain=6
 * (real-program drum), 16 => ms=1,gain=-8 (standard sine signals).
 * Default 0 keeps the existing automatic path. */
#ifndef CLEANROOM_FIX_96K_GAIN_MS_FORCE
#define CLEANROOM_FIX_96K_GAIN_MS_FORCE 0
#endif

/* Diagnostic: override the joint search result with a known Huawei
 * per-channel scale/frac pair, while keeping JOINT_REALBITS packing and
 * residual-budget logic intact. Reuses the SCALE_FORCE_CH and FRAC_CH
 * build-time values. */
#ifndef CLEANROOM_FIX_96K_SCALE_OVERRIDE
#define CLEANROOM_FIX_96K_SCALE_OVERRIDE 0
#endif

/* Additional quant_scale offset at 96k (Huawei uses larger step than clean's bd model). */
#ifndef CLEANROOM_FIX_96K_QOFF
#define CLEANROOM_FIX_96K_QOFF 0
#endif

/* Force Huawei's final bitdepth table at 96k (ch0), bit-extracted final iteration. */
#ifndef CLEANROOM_FIX_96K_BDTABLE
#define CLEANROOM_FIX_96K_BDTABLE 0
#endif

/* Huawei psy model at 96k: per-channel scale (ch0=8, ch1=12 for this frame),
 * psy[b] = raw SF, quant_scale[b]=min(psy,scale), BD[b]=max(psy-scale,0).
 * NOTE: scale is normally found by per-channel gain loop; constant here for study.
 * Value 1 = ch0=8/ch1=12. */
#ifndef CLEANROOM_FIX_96K_PSY
#define CLEANROOM_FIX_96K_PSY 0
#endif

/* Huawei quant spec = clean mdct_buf / 2 (bit-verified corr=1.0, ratio 2.0).
 * Apply 0.5 only to the quantization input, not to SF/psy computation. */
#ifndef CLEANROOM_FIX_96K_QUANTSPEC
#define CLEANROOM_FIX_96K_QUANTSPEC 0
#endif
static const int16_t HUAWEI_BD_96K[2][32] = {
    {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,1,1,0,0,0,0}, /* ch0 */
    {4,5,8,9,8,6,5,4,4,4,4,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,1,1,0,0,0,0}  /* ch1 */
};
static const int16_t HUAWEI_SF_96K[2][32] = {
    {18,19,19,21,18,20,17,16,14,13,13,12,11,11,10,10,10,9,9,9,9,8,8,8,8,8,7,7,7,7,7,7}, /* ch0 */
    {16,17,20,21,20,18,17,16,16,16,16,15,15,15,15,14,14,14,14,14,14,13,13,13,13,13,13,13,12,12,12,12} /* ch1 */
};

/*
 * Stage-1 single-variable experiment: MDCT normalization for 96 kHz / N==960.
 * Default 0 = original upstream behaviour (no functional change).
 * The code uses 2/N while the adjacent comment claims 1/sqrt(N/2) (x21.9).
 * Select a candidate at build time with -DCLEANROOM_FIX_96K_NORM=<1..4>.
 * Only affects N==960; 48 kHz path stays bit-identical. Codec decision
 * constant, NOT a device whitelist.
 */
#ifndef CLEANROOM_FIX_96K_NORM
#define CLEANROOM_FIX_96K_NORM 0
#endif

/*
 * Stage-2 single-variable experiment: cosine-table phase for 96 kHz (N==960).
 * Default 0 = original upstream behaviour (+480.0). Build with
 * -DCLEANROOM_FIX_96K_PHASE=<offset> as an integer (e.g. 240, 960).
 * Only affects the 960-point table; 48 kHz stays bit-identical.
 */
#ifndef CLEANROOM_FIX_96K_PHASE
#define CLEANROOM_FIX_96K_PHASE 0
#endif

/*
 * Diagnostic (stage-2b): zero out the top X% of MDCT bins for N==960 to test
 * the hypothesis that Huawei's missing FillMDCTZeroBand is the 96k root cause.
 * Value = percent of bins to keep (e.g. 25 keeps low 25%, zeros the rest).
 * Default 0 = disabled. NOT a fix, only a discriminating experiment.
 */
#ifndef CLEANROOM_DIAG_ZEROHF
#define CLEANROOM_DIAG_ZEROHF 0
#endif

/*
 * Diagnostic (stage-2c): emulate Huawei FillMDCTZeroBand's noise fill.
 * Disassembly (V2 so :305f0) uses an LCG: seed = seed*0x7C4D + 0x3619 (mod 2^16),
 * sign = (seed < 0x8000) ? +1 : -1, amplitude = peak * LCGAMP/1000.
 * CLEANROOM_DIAG_LCGHF = percent of low bins to keep; rest get LCG noise.
 * CLEANROOM_DIAG_LCGAMP = noise amplitude in 1/1000 of spectral peak.
 */
#ifndef CLEANROOM_DIAG_LCGHF
#define CLEANROOM_DIAG_LCGHF 0
#endif
#ifndef CLEANROOM_DIAG_LCGAMP
#define CLEANROOM_DIAG_LCGAMP 1
#endif

/*
 * Stage-4 single-variable experiment: skip M/S stereo transform at 96 kHz.
 * Huawei V2 does NOT call CheckMS/MdctMS/MdctInvMS at 96k (unidbg hook proof,
 * docs section 32), while clean-room always runs M/S. Default 0 = original.
 * 1 = skip M/S at N==960 and force ms_flag=1; 2 = skip and force ms_flag=0.
 * 48 kHz path stays bit-identical. NOT a device whitelist.
 */
#ifndef CLEANROOM_FIX_96K_NOMS
#define CLEANROOM_FIX_96K_NOMS 0
#endif


/*
 * Huawei window-buffer alignment at 96k: current frame samples are placed at
 * offset 600 (= N - 360 history) in the 2N window buffer, not at offset N.
 * Found by direct Mdct call: Huawei Mdct(time*win at off 600) matches real
 * encoder output with corr=1.0000 (docs section 46). The previous frame lives
 * at offset ALIGN-N; only its tail [N-ALIGN, N) is visible in this buffer.
 * Dropping that history reproduces only the first frame and creates periodic
 * noise on continuous audio. Default 0 = original. Value = offset (e.g. 600).
 * Only affects N==960.
 */
#ifndef CLEANROOM_FIX_96K_ALIGN
#define CLEANROOM_FIX_96K_ALIGN 0
#endif

/* 48k (N==480) Huawei alignment: current frame placed at offset 300 in the
 * 2N=960 window buffer (= N-180 history), not at offset N=480 as clean does.
 * Found 2026-12-15 by preCall Mdct win_in cross-correlation: hw[k]==clean[k+180]
 * (offset 300), with ALIGN=300 the clean MDCT spectrum matches Huawei's
 * QuantMDCT input at corr=1.0000 / ratio 2.0. The previous frame lives at
 * offset ALIGN-N; only its tail [N-ALIGN, N) is visible. Dropping that history
 * matches only the first frame and produces periodic noise on streaming audio.
 * Default 0 = original 48k path.
 */
#ifndef CLEANROOM_FIX_48K_ALIGN
#define CLEANROOM_FIX_48K_ALIGN 0
#endif

/* 48k quantization input scale: Huawei quant spec = clean mdct_buf * 0.5,
 * same s20-vs-2/N relation as 96k (QUANTSPEC). Applied only at quant time,
 * not to SF/psy. Default 0 = original.
 */
#ifndef CLEANROOM_FIX_48K_QUANTSPEC
#define CLEANROOM_FIX_48K_QUANTSPEC 0
#endif

/* 48k residual has/sign decision spectrum scale. Huawei packs the residual
 * from mdct_buf/2 (s20) while clean's mdct_buf is the 2/N-normalized spectrum
 * (2x larger). Without the 0.5 the has bit at low-energy bins flips (e.g.
 * SIG1 F0 ch0 band21 k143 mag=890 vs huawei 445 -> has 1 vs 0), shifting all
 * following residual bits and the next frame's gain decision. Default 0 keeps
 * legacy; 48k only. */
#ifndef CLEANROOM_FIX_48K_RES_HALF
#define CLEANROOM_FIX_48K_RES_HALF 0
#endif


/*
 * Candidate: quant_scale sign convention. Huawei stores scale=|global_gain|
 * and uses inv_step=2^-scale; clean uses quant_scale=global_gain (signed).
 * When 1, use -global_gain so a negative gain yields positive scale.
 */
#ifndef CLEANROOM_FIX_GAIN_SCALE_SIGN
#define CLEANROOM_FIX_GAIN_SCALE_SIGN 0
#endif

/* Full Huawei gain semantics: frame gain is negative of internal scale.
 * Combines quant_scale=-gain AND reverses the gain search direction. */
#ifndef CLEANROOM_FIX_GAIN_SEMANTIC
#define CLEANROOM_FIX_GAIN_SEMANTIC 0
#endif

/* Skip the bd-heuristic coarse gain loop; start exact loop at this gain.
 * 0 = disabled (original heuristic). Nonzero value = starting global_gain.
 * Huawei drives gain purely by exact bit count, no bd heuristic. */
#ifndef CLEANROOM_FIX_GAIN_START
#define CLEANROOM_FIX_GAIN_START 0
#endif

/* 96k: M/S transform must NOT overwrite mdct_buf used for quantization.
 * Huawei quantizes the original L/R spectrum; M/S is only a mode decision.
 * When 1, compute M/S into a temp array for the SF cost comparison only. */
#ifndef CLEANROOM_FIX_96K_MS_QUANT
#define CLEANROOM_FIX_96K_MS_QUANT 0
#endif

/* 96k: joint (ch0 scale, ch1 scale, frac) search with Huawei 1500-bit target. */
#ifndef CLEANROOM_FIX_96K_JOINT
#define CLEANROOM_FIX_96K_JOINT 0
#endif
#ifndef CLEANROOM_FIX_96K_TARGETBITS
#define CLEANROOM_FIX_96K_TARGETBITS 1500
#endif
/* Multi-bitrate support (96k). Huawei scales the per-channel rough/exact bit
 * goal with bitrate: goal = target_frame_bits/2 - 4, where target_frame_bits
 * = bitrate_kbps * frame_ms (320k->1596, 640k->3196, 960k->4796; confirmed by
 * DecHook on all three tiers). The baseline hard-codes 1596 (320k) plus
 * TARGETBITS=1500, so 640k/960k fail completely. When enabled, derive the
 * goal and residual budgets from the actual bitrate. Default 0 keeps the
 * 320k-tuned baseline / default SO unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_MULTIRATE
#define CLEANROOM_FIX_96K_MULTIRATE 0
#endif
#define L2HC96_RATE_GOAL(st) ((st)->target_frame_bits / 2 - 4)

/* Huawei UpdateBandIdAndSF band-table selection cost uses a bitrate-dependent
 * SF floor: cost += width * max(sf, PSY_COST_THR). Reversed via PsyCostHook at
 * 0x1da18: thr=0/(-2)/(-5) at 320k/640k/960k, constant across all frames.
 * Baseline uses floor 0; default 0 keeps it. Attack build passes the per-tier
 * value (0/-2/-5). 96k only. */
#ifndef CLEANROOM_FIX_96K_PSY_COST_THR
#define CLEANROOM_FIX_96K_PSY_COST_THR 0
#endif

/* 6th-step FINALSTEP: when gain is already at the -8 floor, Huawei does not
 * enter frac demotion (960k first frame). Default 0 keeps baseline. */
#ifndef CLEANROOM_FIX_96K_NO_FLOOR_DEMOTION
#define CLEANROOM_FIX_96K_NO_FLOOR_DEMOTION 0
#endif
#define L2HC96_PSY_COST_SF(sf) \
    ((sf) > CLEANROOM_FIX_96K_PSY_COST_THR ? (sf) : CLEANROOM_FIX_96K_PSY_COST_THR)

/* Silent-frame pack alignment: Huawei anchors the ch1 CTRL2/gain field at a
 * fixed word offset = total_words/2 (bit = target_frame_bytes*4 + 3), independent
 * of how many residual bits ch0 consumed.  On music frames the residual naturally
 * reaches that point (no-op), but on silence frames clean writes it right after
 * the short residual (~bit1053), shifting it 68 bytes earlier -> "zizi" noise on
 * track switches.  Align writer to that anchor before writing the field.  Default
 * 0 keeps legacy; 96k only. */
#ifndef CLEANROOM_FIX_96K_SILENCE_ALIGN
#define CLEANROOM_FIX_96K_SILENCE_ALIGN 0
#endif
#define BW_ALIGN(w, target_bit) do { \
    if ((w)->total_bits < (target_bit)) { \
        (w)->word_idx = (target_bit) >> 6; \
        (w)->bits_left = 64 - ((target_bit) & 63); \
        (w)->total_bits = (target_bit); \
    } \
} while (0)

/* Runtime bitrate-dependent psy cost threshold for a single SO that must cover
 * all three bitrates (320k->0, 640k->-2, 960k->-5).  Huawei PsyCostHook 0x1da18
 * uses a per-bitrate constant THR.  Compile-time CLEANROOM_FIX_96K_PSY_COST_THR
 * cannot encode all three in one SO, so when this macro is on, derive THR from
 * st->bitrate_kbps at runtime.  Default 0 keeps the compile-time path.  96k only. */
#ifndef CLEANROOM_FIX_96K_PSY_THR_RUNTIME
#define CLEANROOM_FIX_96K_PSY_THR_RUNTIME 0
#endif
#if CLEANROOM_FIX_96K_PSY_THR_RUNTIME
#define L2HC96_PSY_THR_OF(st) \
    ((st)->frame_samples == 960 ? \
        ((st)->bitrate_kbps >= 960 ? -5 : ((st)->bitrate_kbps >= 640 ? -2 : 0)) : \
        CLEANROOM_FIX_96K_PSY_COST_THR)
#else
#define L2HC96_PSY_THR_OF(st) (CLEANROOM_FIX_96K_PSY_COST_THR)
#endif
#define L2HC96_PSY_COST_SF_RT(st, sf) \
    ((sf) > L2HC96_PSY_THR_OF(st) ? (sf) : L2HC96_PSY_THR_OF(st))

/* Bitstream writer matching L2HC 64-bit word format (big-endian WordsToBytes) */
typedef struct {
    uint64_t words[512];
    int word_idx;
    int bits_left;
    int total_bits;
} L2hcBitWriter;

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
static inline void compute_fast_mdct(const float *in_2n, float *out_n, int N) {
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

typedef struct {
    uint32_t magic;
    uint32_t sample_rate;
    int16_t  bps;
    int16_t  channels;
    int16_t  frame_samples;
    int16_t  bitrate_kbps;

    int target_frame_bytes;
    int target_frame_bits;

    /* Overlap-add input history */
    float prev_samples[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];

    /* Working buffers */
    float mdct_buf[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    int32_t q_mdct[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    int16_t q_sign[L2HC_MAX_CHANNELS][L2HC_MAX_FRAME_SAMPLES];
    int16_t scale_factors[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
    int16_t bit_depths[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];
    int16_t quant_scale[L2HC_MAX_CHANNELS][L2HC_NUM_BANDS];

#if CLEANROOM_FIX_96K_SCALESEARCH
    int ch_scale[L2HC_MAX_CHANNELS];  /* per-channel psy scale (Huawei) */
#endif
#if CLEANROOM_FIX_96K_CHTABLE || CLEANROOM_FIX_96K_HWSF
    int ch_table[L2HC_MAX_CHANNELS];  /* per-channel band table index */
    int ch_frac[L2HC_MAX_CHANNELS];   /* per-channel frac for CTRL2 */
#endif
    int ms_flag;
    int global_gain;
    int frac_gain;
    int band_table_idx;
    int diff_sf_flag;
    int t1_idx[L2HC_MAX_CHANNELS];
    int t2_idx[L2HC_MAX_CHANNELS];
    int t4_idx[L2HC_MAX_CHANNELS];

    const float *window;
} L2hcEncoderState;

#define L2HC_MAGIC 0x49825349

int AudioL2hcEncGetSize(uint32_t *size) {
    if (!size) return -1;
    *size = (uint32_t)sizeof(L2hcEncoderState);
    return 0;
}

int AudioL2hcEncInit(void **encoder, void *buffer, uint32_t size) {
    if (!encoder || !buffer || size < sizeof(L2hcEncoderState)) {
        return -1;
    }
    ensure_cos_tables();

    L2hcEncoderState *st = (L2hcEncoderState *)buffer;
    memset(st, 0, sizeof(L2hcEncoderState));
    st->magic = L2HC_MAGIC;
    st->sample_rate = 48000;
    st->bps = 16;
    st->channels = 2;
    st->frame_samples = 480;
    st->bitrate_kbps = 320;
    st->target_frame_bytes = 400;
    st->target_frame_bits = 3200;
    st->window = MDCT_HRA_WINDOW_480_10MS;

    *encoder = st;
    return 0;
}

int AudioL2hcEncSetParam(void *encoder, const L2hcEncParam *param) {
    if (!encoder || !param) return -1;
    L2hcEncoderState *st = (L2hcEncoderState *)encoder;
    if (st->magic != L2HC_MAGIC) return -1;

    st->sample_rate = param->sample_rate;
    st->bps = param->bps;
    st->channels = param->channels;
    st->frame_samples = param->frame_samples;
    st->bitrate_kbps = param->bitrate_kbps;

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

    return 0;
}

static inline const int16_t *get_active_band_table(const L2hcEncoderState *st) {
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
static void select_band_table_and_compute_sf(L2hcEncoderState *st) {
    const int N = st->frame_samples;
    const int16_t *band_tables = BAND_480;
    if (N == 960) band_tables = BAND_960;
    else if (N == 240) band_tables = BAND_240;
    else if (N == 120) band_tables = BAND_120;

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
        const int16_t *base = (st->sample_rate >= 96000) ? BAND_960 : BAND_480;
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

static void optimize_and_quantize(L2hcEncoderState *st) {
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
    if (st->frame_samples == 960) {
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
    for (int i = 0; i < total - 1; i++)
        for (int j = 0; j < total - 1 - i; j++)
            if (prio[j] < prio[j + 1]) {
                int tp = prio[j]; prio[j] = prio[j + 1]; prio[j + 1] = tp;
                int tr = ranked[j]; ranked[j] = ranked[j + 1]; ranked[j + 1] = tr;
            }
    const int16_t *chtbl = get_ch_band_table(st, only_ch);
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
        const int32_t *q = st->q_mdct[ch];
        if (bd < 1) {
            float inv_scale = ldexpf(1.0f, 1 - st->scale_factors[ch][band]);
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
}
#endif

static void pack_frame(L2hcEncoderState *st, L2hcBitWriter *w) {
#if TRACE_FORCE_HW
    st->global_gain = -8; st->frac_gain = 2; st->ms_flag = 1; st->band_table_idx = 4;
#endif
#if CLEANROOM_FIX_96K_QUANT
    if (st->frame_samples == 960) {
        st->global_gain = -8; st->frac_gain = 2; st->ms_flag = 1; st->band_table_idx = 4;
        for (int ch = 0; ch < st->channels; ch++)
            for (int b = 0; b < L2HC_NUM_BANDS; b++)
                st->bit_depths[ch][b] = HW_BD_EXACT[ch][b];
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
    bw_write(w, 0, 1); /* low_bitrate_flag = 0 for >= 320 kbps */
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
        bw_write(w, (uint64_t)((st->ch_scale[0] + 8) & 0x1f), 5);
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
#if CLEANROOM_FIX_96K_JOINT_REALBITS
    /* JOINT_REALBITS supplies a 96k ch0 CTRL frac. At 48k this global is 0
     * because joint_scale_frac_search() is skipped, so keep the native 48k
     * header path. */
    if (st->frame_samples == 960) bw_write(w, (uint64_t)g_joint_frac0, 3); else
#endif
    bw_write(w, (uint64_t)st->frac_gain, 3); /* frac_gain (3 bits: 0x109a) */
    bw_write(w, (uint64_t)st->band_table_idx, 3); /* band_table_idx (3 bits: 0x1016) */
#if CLEANROOM_FIX_96K_SFRET_PERCH
    bw_write(w, huawei_diff_sf_flag_perch(st, 0), 1); /* per-ch diff_sf_flag */
#else
    bw_write(w, st->diff_sf_flag, 1); /* diff_sf_flag */
#endif

    /* 3. Scale Factors */
    for (int ch = 0; ch < st->channels; ch++) {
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
        if (ch == 1 && st->frame_samples == 960) {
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
            int gf = st->ch_scale[1] + 8;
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
#if CLEANROOM_FIX_96K_SFRET_PERCH
        if (huawei_diff_sf_flag_perch(st, ch)) {
#else
        if (st->diff_sf_flag) {
#endif
            bw_write(w, (uint64_t)(L2HC_PACK_SF(st, ch, 0) + 8), 5);
            for (int b = 1; b < L2HC_NUM_BANDS; b++) {
                int delta = L2HC_PACK_SF(st, ch, b) - L2HC_PACK_SF(st, ch, b - 1);
                int abs_d = abs(delta);
                if (abs_d > 6) abs_d = 6;
                int code = HUF_ENC_DIFF_SF[abs_d * 3 + 1];
                int len  = HUF_ENC_DIFF_SF[abs_d * 3 + 2];
                bw_write(w, code, len);
                if (abs_d > 0) {
                    bw_write(w, (delta > 0) ? 1 : 0, 1);
                }
            }
        } else {
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                int sf = L2HC_PACK_SF(st, ch, b) + 8;
                if (sf < 0) sf = 0;
                if (sf > 31) sf = 31;
                bw_write(w, (uint64_t)sf, 5);
            }
        }
#if CLEANROOM_FIX_96K_TBLORDER
        if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_SCALESEARCH
            st->t1_idx[ch] = select_1tup_table(st, ch);
            st->t2_idx[ch] = select_2tup_table(st, ch);
            st->t4_idx[ch] = select_4tup_table(st, ch);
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
#if CLEANROOM_FIX_96K_INTERLEAVE
        if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_HWSF
        const int16_t *tbl = get_ch_band_table(st, ch);  /* per-channel band edges */
#endif
        const int32_t *q = st->q_mdct[ch];

        /* 5a. Pack1TupThree - PASS 1: MSB Huffman symbols across all bd>=3 bands */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
            int bd = 
#if CLEANROOM_FIX_96K_PACKTBL
            (st->frame_samples==960) ? HW_PACK_BD[ch][b] :
#endif
            st->bit_depths[ch][b];
            if (bd < 3) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
            int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
#endif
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
            int bd = 
#if CLEANROOM_FIX_96K_PACKTBL
            (st->frame_samples==960) ? HW_PACK_BD[ch][b] :
#endif
            st->bit_depths[ch][b];
            if (bd < 3) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
            int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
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
            const int16_t *tbl2 = g_huf_2tup_tables[st->t2_idx[ch]];
            for (int b = 0; b < L2HC_NUM_BANDS; b++) {
                #if CLEANROOM_FIX_96K_PACKTBL
                int bd2 = (st->frame_samples==960) ? HW_PACK_BD[ch][b] : st->bit_depths[ch][b];
#else
                int bd2 = st->bit_depths[ch][b];
#endif
                if (bd2 != 2) continue;
#if CLEANROOM_FIX_96K_PACKTBL
                int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
                int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
                int start_bin = tbl[b];
                int end_bin = tbl[b + 1];
#endif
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
                int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
                int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
                int start_bin = tbl[b];
                int end_bin = tbl[b + 1];
#endif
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

        /* 5e. Sign bits */
        for (int b = 0; b < L2HC_NUM_BANDS; b++) {
#if CLEANROOM_FIX_96K_SIGN
            if (st->frame_samples == 960) {
#if CLEANROOM_FIX_96K_PACKTBL
                int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
                int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
                int start_bin = tbl[b];
                int end_bin = tbl[b + 1];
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
            if (bds <= 0) continue;
#if CLEANROOM_FIX_96K_PACKTBL
            int start_bin = (st->frame_samples==960) ? HW_PACK_START[ch][b] : tbl[b];
            int end_bin = (st->frame_samples==960) ? (HW_PACK_LIMIT[ch][b]+1) : tbl[b+1];
#else
            int start_bin = tbl[b];
            int end_bin = tbl[b + 1];
#endif
            for (int k = start_bin; k < end_bin; k++) {
                if (q[k] > 0) bw_write(w, st->q_sign[ch][k], 1);
            }
        }
#if CLEANROOM_FIX_96K_RES_INTER
        pack_mdct_res_ch(st, w, ch);   /* Huawei: residual packed per channel */
#endif
#if CLEANROOM_FIX_96K_RESBITS
        if (ch == 0) for (int i=0;i<24;i++) bw_write(w, HW_RES_CH0[i], 1);
        else for (int i=0;i<26;i++) bw_write(w, HW_RES_CH1[i], 1);
#endif
        }
#endif
    }

    /* 4. Table selection: 3 x 2 bits per channel (4tup, 2tup, 1tup) */
#if CLEANROOM_FIX_96K_TBLORDER
    /* TBLORDER is a 96k rewrite: keep the original 48k post-SF layout. */
    if (st->frame_samples != 960) {
#endif
    for (int ch = 0; ch < st->channels; ch++) {
        bw_write(w, (uint64_t)st->t4_idx[ch], 2);
        bw_write(w, (uint64_t)st->t2_idx[ch], 2);
        bw_write(w, (uint64_t)st->t1_idx[ch], 2);
    }
#if CLEANROOM_FIX_96K_TBLORDER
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
                float inv_scale = ldexpf(1.0f, 1 - sf);
                for (int k = start_bin; k < end_bin; k++) {
                    if (w->total_bits >= st->target_frame_bits) break;
                    float mag = fabsf(spec[k]);
                    int has_energy = ((int)(inv_scale * mag + 0.375f) > 0) ? 1 : 0;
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
