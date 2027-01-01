#ifndef CLEANROOM_144_NATIVE
#define CLEANROOM_144_NATIVE 0
#endif
#ifndef NATIVE_SF
#define NATIVE_SF CLEANROOM_144_NATIVE
#endif
#ifndef NATIVE_Q
#define NATIVE_Q CLEANROOM_144_NATIVE
#endif
#ifndef NATIVE_HDR
#define NATIVE_HDR CLEANROOM_144_NATIVE
#endif
#ifndef NATIVE_BTBL
#define NATIVE_BTBL CLEANROOM_144_NATIVE
#endif
#ifndef NATIVE_NB
#define NATIVE_NB CLEANROOM_144_NATIVE
#endif

#define L2HC_MAX_CHANNELS 2
#define L2HC_MAX_FRAME_SAMPLES 960
#define L2HC_NUM_BANDS 32

/*
 * Low-rate psy SNS first pass (Huawei MdctSNS1 0x16e40) for ch0.
 * Huawei ch0 smooth input = sf0[b] + (sf1[b] > sf0[b] ? 1 : 0), while the
 * upstream clean-room path smooths sf0 directly. Reverse-engineered and
 * verified bit-exact against Huawei psy_in on 95/100 t1 frames. Default 0
 * keeps the original behaviour; enable only for de-injection experiments.
 */
#ifndef CLEANROOM_FIX_LO_SNS_CH0_MAX
#define CLEANROOM_FIX_LO_SNS_CH0_MAX 0
#endif

/*
 * Full Huawei MdctSNS1(0x16e40) reproduction (de-injection experiment).
 * Reverse-engineered 2026-12-18 via CodeHook per-pass dumps + Python fitting:
 *   - first pass is bidirectional write-back into the SMALLER channel:
 *       if sf0>sf1: ch1[b] = sf0[b] - trunc(s0*df)   (ch0 unchanged)
 *       if sf1>sf0: ch0[b] = sf1[b] - trunc(s0*df)   (ch1 unchanged)
 *       df = |sf0-sf1|; s0 = 0.5 for M/S frames (Huawei x0[0]==0), else 0.75.
 *   - pass2 and pass3 are IN-PLACE (prev reads the already-updated value).
 * Verified bit-exact against Huawei psy_in on 100/100 t1 frames. Default 0
 * keeps original behaviour; enable only for de-injection experiments.
 */
#ifndef CLEANROOM_FIX_LO_SNS_FULL
#define CLEANROOM_FIX_LO_SNS_FULL 0
#endif
/* Self-produced Huawei CheckMS() M/S decision (generic, no frame table). */
#ifndef CLEANROOM_FIX_LO_SNS_MS_AUTO
#define CLEANROOM_FIX_LO_SNS_MS_AUTO 0
#endif
/* Reuse exact Huawei CheckMS@0x1dbb8 before MdctSNS1 psy so s0=0.75 when
 * header ms_flag=1 and 0.5 otherwise (psy runs before CheckMS in Apply). */
#ifndef CLEANROOM_FIX_LO_SNS_MS_EXACT
#define CLEANROOM_FIX_LO_SNS_MS_EXACT 0
#endif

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
#ifndef CLEANROOM_FIX_144_PACKTBL
#define CLEANROOM_FIX_144_PACKTBL 0
#endif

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
/* Rough binary-search equality exit: Huawei EncodeMDCT 0x20310-0x2034c
 * compares CountBitsRough+head against ec and exits immediately on equality
 * (b.le -> b.ge), keeping the current gain without another demotion step.
 * Legacy self stepped down on equality at every 16/8/4/2/1 pass, which
 * desynchronised ch1 at 573/715 kbps. Default 0 keeps the default SO
 * unchanged; 96k-only. */
#ifndef CLEANROOM_FIX_96K_ROUGH_EQ_EXIT
#define CLEANROOM_FIX_96K_ROUGH_EQ_EXIT 0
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
/* Huawei PackMDCTRes consumes exactly its ch0 residual budget: when the ranked
 * band walk exhausts before the budget is full, the remaining bits are written
 * as zeros before the ch1 residual segment starts. */
#ifndef CLEANROOM_FIX_96K_RES_BUDGET_FILL
#define CLEANROOM_FIX_96K_RES_BUDGET_FILL 0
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

/* 44.1kHz/N=480 exact Huawei FFT240 MDCT (hw_mdct480.h).
 * Default 0 = original cos-table MDCT; enabled only for 44.1k in unified build.sh.
 */
#ifndef CLEANROOM_FIX_48K_HW_MDCT_FFT
#define CLEANROOM_FIX_48K_HW_MDCT_FFT 0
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

/* Huawei PackMDCTRes @0x2085c-0x20890 derives the bd<1 has_energy scale as
 * 256.0f / (float)(int32_t)(1u << ((sf + 7) & 31)) using a 32-bit integer LSL.
 * For sf <= -8 the shift wraps (sf=-8 -> INT_MIN -> inv_scale < 0), forcing
 * has_energy=0 on those bands; ldexpf(1.0f, 1-sf) diverges there. Default 0. */
#ifndef CLEANROOM_FIX_48K_RES_INV_SCALE
#define CLEANROOM_FIX_48K_RES_INV_SCALE 0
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

/* 96k <320k only: Huawei's UpdateBandIdAndSF converts the L/R MDCT pair to
 * mid/side before GetScaleFactor/QuantMDCT.  The normal 96k path (320k and
 * above) must keep L/R, so this is a separate guarded option and is off by
 * default.  When enabled the transform is applied once, after band-table
 * selection and before the joint gain/scale search + quantization. */
#ifndef CLEANROOM_FIX_LO_MS_SPECTRUM
#define CLEANROOM_FIX_LO_MS_SPECTRUM 0
#endif

/* 96k <320k only: Huawei's low-rate spectral packer uses the *Sign variants:
 * for every bd>=3 coefficient it writes Huffman MSB, then the (bd-3) LSB bits,
 * then the sign bit immediately.  The converged >=320k path keeps the global
 * MSB/LSB/sign pass order, so this is a separate guarded option. */
#ifndef CLEANROOM_FIX_LO_PACK1TUP_SIGN
#define CLEANROOM_FIX_LO_PACK1TUP_SIGN 0
#endif

/* 96k <320k only: Huawei interprets QuantMDCT band boundaries with the common
 * selected low-rate band table for both channels.  The per-channel table index
 * in the ch1 header is a companion field for the bitstream, not the QuantMDCT
 * boundary source.  Default off so >=320k and 48k paths stay byte-identical. */
#ifndef CLEANROOM_FIX_LO_QUANT_COMMON_TBL
#define CLEANROOM_FIX_LO_QUANT_COMMON_TBL 0
#endif

/* Diagnostic overrides for 96k <320k only.  Huawei's low-rate gain is mostly a
 * bitrate step (96k->13, 144k->12, 192k->11, 256k->10, 288k->9/10) while frac
 * adapts per frame.  These compile-time knobs isolate q/packing from search. */
#ifndef CLEANROOM_FIX_LO_GAIN_FORCE
#define CLEANROOM_FIX_LO_GAIN_FORCE -1
#endif
#ifndef CLEANROOM_FIX_LO_FRAC_FORCE
#define CLEANROOM_FIX_LO_FRAC_FORCE -1
#endif
/* 96k <320k only: Huawei CountBitsRough/CountBitsExact share the channel-0
 * coding-table boundary for both channels, and the stereo reservoir head is
 * added once per frame (not once per channel).  Guarded default-0 so the
 * converged release byte stream is unchanged. */
#ifndef CLEANROOM_FIX_LO_BITCOST_ALIGN
#define CLEANROOM_FIX_LO_BITCOST_ALIGN 0
#endif
/* 96k <320k only: two-stage gain/frac search using aligned rough/exact
 * bit-cost metrics.  Still experimental; default-0 keeps the proven search. */
#ifndef CLEANROOM_FIX_LO_GAIN_2PHASE
#define CLEANROOM_FIX_LO_GAIN_2PHASE 0
#endif
/* 96k <320k only: faithful two-stage gain/frac state machine reverse
 * engineered from Huawei EncodeMDCT 0x20200-0x205c8 (joint rough binary
 * search + frac demotion, then exact-bit frac refinement).  Experimental;
 * default-0 keeps the proven heuristic search. */
#ifndef CLEANROOM_FIX_LO_GAIN_HWSTATE
#define CLEANROOM_FIX_LO_GAIN_HWSTATE 0
#endif

/* 96k <320k only: replace the legacy high-to-low frac demotion with the
 * weighted reservoir allocator reverse engineered from Huawei 0x17840.
 * Weights are derived from SF, budget = active_samples * frac >> 3, and the
 * selected band's weight is recomputed with a central SF difference. */
#ifndef CLEANROOM_FIX_LO_WEIGHTED_DEMOTION
#define CLEANROOM_FIX_LO_WEIGHTED_DEMOTION 0
#endif
#ifndef CLEANROOM_FIX_LO_ROUGH_SHARED_W
#define CLEANROOM_FIX_LO_ROUGH_SHARED_W 0
#endif
#ifndef CLEANROOM_FIX_LO_FLAG_AUTO
#define CLEANROOM_FIX_LO_FLAG_AUTO 0
#endif
#ifndef CLEANROOM_FIX_LO_SILENCE_ZERO
#define CLEANROOM_FIX_LO_SILENCE_ZERO 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_X24
#define CLEANROOM_FIX_LO_W3_X24 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_ACTIVE
#define CLEANROOM_FIX_LO_W3_ACTIVE 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_ACTIVE_DA2
#define CLEANROOM_FIX_LO_W3_ACTIVE_DA2 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_X24_DA2
#define CLEANROOM_FIX_LO_W3_X24_DA2 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_MAXBIN
#define CLEANROOM_FIX_LO_W3_MAXBIN 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_MAXBIN_300
#define CLEANROOM_FIX_LO_W3_MAXBIN_300 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_300
#define CLEANROOM_FIX_LO_WIDE_300 0
#endif
#ifndef CLEANROOM_FIX_LO_QMAX_ZERO2_300
#define CLEANROOM_FIX_LO_QMAX_ZERO2_300 0
#endif
#ifndef CLEANROOM_FIX_LO_CHECKMS_300
#define CLEANROOM_FIX_LO_CHECKMS_300 0
#endif
#ifndef CLEANROOM_FIX_LO_SNS_MS_300
#define CLEANROOM_FIX_LO_SNS_MS_300 0
#endif
#ifndef CLEANROOM_FIX_LO_W3_ACTIVE_144
#define CLEANROOM_FIX_LO_W3_ACTIVE_144 0
#endif
#ifndef CLEANROOM_FIX_LO_MS_WIDE_300
#define CLEANROOM_FIX_LO_MS_WIDE_300 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_NB32
#define CLEANROOM_FIX_LO_WIDE_NB32 0
#endif
#ifndef CLEANROOM_FIX_LO_TAIL_QS_THR
#define CLEANROOM_FIX_LO_TAIL_QS_THR 0
#endif
#ifndef CLEANROOM_FIX_LO_CALCPSY_CLAMP
#define CLEANROOM_FIX_LO_CALCPSY_CLAMP 0
#endif
#ifndef CLEANROOM_FIX_LO_STAGEA_GOAL5
#define CLEANROOM_FIX_LO_STAGEA_GOAL5 0
#endif
#ifndef CLEANROOM_FIX_LO_TAIL_SILENT_BR
#define CLEANROOM_FIX_LO_TAIL_SILENT_BR 0
#endif
#ifndef CLEANROOM_FIX_LO_COST_EXACT
#define CLEANROOM_FIX_LO_COST_EXACT 0
#endif
#ifndef CLEANROOM_FIX_LO_COST_SF_CLAMP
#define CLEANROOM_FIX_LO_COST_SF_CLAMP 0
#endif

#ifndef CLEANROOM_FIX_LO_TAIL_PEAK_ORDER
#define CLEANROOM_FIX_LO_TAIL_PEAK_ORDER 0
#endif

#ifndef CLEANROOM_FIX_LO_WIDE_SF_NO_SMOOTH
#define CLEANROOM_FIX_LO_WIDE_SF_NO_SMOOTH 0
#endif

#ifndef CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF
#define CLEANROOM_FIX_LO_WIDE_CHECKDIFFSF 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_EXACT
#define CLEANROOM_FIX_LO_WIDE_EXACT 0
#endif
#ifndef CLEANROOM_FIX_LO_HEAD_W3
#define CLEANROOM_FIX_LO_HEAD_W3 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_N32
#define CLEANROOM_FIX_LO_WIDE_N32 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_PSY
#define CLEANROOM_FIX_LO_WIDE_PSY 0
#endif
#ifndef CLEANROOM_FIX_LO_HEAD_EXACT
#define CLEANROOM_FIX_LO_HEAD_EXACT 0
#endif
#ifndef CLEANROOM_FIX_LO_SF_W3_MAXBIN
#define CLEANROOM_FIX_LO_SF_W3_MAXBIN 0
#endif
#ifndef CLEANROOM_FIX_LO_QMAX_ZERO2
#define CLEANROOM_FIX_LO_QMAX_ZERO2 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_QCLAMP
#define CLEANROOM_FIX_LO_WIDE_QCLAMP 0
#endif
#ifndef CLEANROOM_FIX_LO_SF_MS_W22
#define CLEANROOM_FIX_LO_SF_MS_W22 0
#endif
#ifndef CLEANROOM_FIX_LO_SF_DIFF_HUF
#define CLEANROOM_FIX_LO_SF_DIFF_HUF 0
#endif
#ifndef CLEANROOM_FIX_LO_DEM_EXACT
#define CLEANROOM_FIX_LO_DEM_EXACT 0
#endif
#ifndef CLEANROOM_FIX_LO_DEM_HWEXACT
#define CLEANROOM_FIX_LO_DEM_HWEXACT 0
#endif
#ifndef CLEANROOM_FIX_LO_DEM_TIE
#define CLEANROOM_FIX_LO_DEM_TIE 0
#endif
#ifndef CLEANROOM_FIX_LO_WIDE_SIGN
#define CLEANROOM_FIX_LO_WIDE_SIGN 0
#endif
#ifndef CLEANROOM_FIX_LO_MS_EXACT
#define CLEANROOM_FIX_LO_MS_EXACT 0
#endif
#ifndef CLEANROOM_TRACE_LO_DEM
#define CLEANROOM_TRACE_LO_DEM 0
#endif
#ifndef CLEANROOM_TRACE_QVAL_FULL
#define CLEANROOM_TRACE_QVAL_FULL 0
#endif
#ifndef CLEANROOM_TRACE_LO_BITS
#define CLEANROOM_TRACE_LO_BITS 0
#endif
#ifndef CLEANROOM_FIX_LO_TAIL_RES
#define CLEANROOM_FIX_LO_TAIL_RES 0
#endif
#ifndef CLEANROOM_FIX_LO_GAIN_AUTO
#define CLEANROOM_FIX_LO_GAIN_AUTO 0
#endif
#ifndef CLEANROOM_FIX_LO_GAIN_SEARCH
/* Huawei low-rate gain search: first (gain,frac) with packed bits <= target+33.
 * Restores scale_factors per trial; explicit best g/f avoids loop off-by-one.
 * Reverse-engineered 2026-12-17; guarded to N==960 && bitrate<320. */
#define CLEANROOM_FIX_LO_GAIN_SEARCH 0
#endif
#ifndef CLEANROOM_FIX_LO_SEARCH_MARGIN
#define CLEANROOM_FIX_LO_SEARCH_MARGIN 40
#endif
#ifndef CLEANROOM_FIX_LO_SF_MS
#define CLEANROOM_FIX_LO_SF_MS 0
#endif

/* 96k <320k only: Huawei SF arrays are the same 32-band values as the 320k
 * path, while QuantMDCT/packing use the 480-bin low-rate table.  Enable this
 * to compute SF from BAND_960/ch_table boundaries instead of low-rate bands. */
#ifndef CLEANROOM_FIX_LO_SF_960
#define CLEANROOM_FIX_LO_SF_960 0
#endif

#ifndef CLEANROOM_FIX_LO_TIDX_BOUND_CH0
#define CLEANROOM_FIX_LO_TIDX_BOUND_CH0 1
#endif


/* Compute low-rate psy offsets from SF via the reverse-engineered Huawei
 * MdctSNS1 spectral-noise-shaping integer algorithm (99% bit-exact). */
#ifndef CLEANROOM_FIX_LO_SNS_PSY
#define CLEANROOM_FIX_LO_SNS_PSY 0
#endif
#ifndef CLEANROOM_FIX_LO_CHECKMS_ROUNDTRIP
#define CLEANROOM_FIX_LO_CHECKMS_ROUNDTRIP 0
#endif

#ifndef CLEANROOM_FIX_LO_SF_ENDM1
#define CLEANROOM_FIX_LO_SF_ENDM1 0
#endif

#ifndef CLEANROOM_FIX_LO_SF_RAW
#define CLEANROOM_FIX_LO_SF_RAW 0
#endif

#ifndef CLEANROOM_FIX_LO_SF_BOUND_T7
#define CLEANROOM_FIX_LO_SF_BOUND_T7 0
#endif

/* Huawei low-rate SF: GetScaleFactor on raw MS spectrum using the frame's
 * SELECTED band_table_idx boundaries, then SpecSmooth phase-4 + SFsmooth. */
#ifndef CLEANROOM_FIX_LO_SF_SPEC
#define CLEANROOM_FIX_LO_SF_SPEC 0
#endif
#ifndef CLEANROOM_FIX_LO_SF_SPEC_MAXBIN
#define CLEANROOM_FIX_LO_SF_SPEC_MAXBIN 280
#endif
#ifndef CLEANROOM_FIX_LO_SF_MSSPEC
#define CLEANROOM_FIX_LO_SF_MSSPEC 0
#endif
#ifndef CLEANROOM_FIX_LO_BIN280_QUANT
#define CLEANROOM_FIX_LO_BIN280_QUANT 0
#endif
#ifndef CLEANROOM_FIX_LO_MS_QUANT
#define CLEANROOM_FIX_LO_MS_QUANT 0
#endif
/* Huawei UpdatePsyQuantScaleQuater weight update: the next-SF for the
 * central difference is always sf[b+1]; the old b==flag special case
 * (next=p-1) is wrong and shifts band1 demotion, which cascades into
 * BD/q/table-index/tail differences.  Guarded default-0. */
#ifndef CLEANROOM_FIX_LO_DEM_NEXT
#define CLEANROOM_FIX_LO_DEM_NEXT 0
#endif

/* Explicit low-rate decision-layer skeleton (stage 1).  Default 0 keeps the
 * current encoder byte-identical.  When enabled it only exposes types and a
 * non-mutating shadow probe; downstream apply hooks stay not-ready until the
 * corresponding truth gates pass. */
#ifndef CLEANROOM_FIX_LO_DECISION_V2
#define CLEANROOM_FIX_LO_DECISION_V2 0
#endif
#ifndef CLEANROOM_FIX_LO_DECISION_MAXBIN
#define CLEANROOM_FIX_LO_DECISION_MAXBIN 280
#endif
#ifndef CLEANROOM_TRACE_LO_DECISION_V2
#define CLEANROOM_TRACE_LO_DECISION_V2 0
#endif
/* Gate-only truth fixture for lrd_evaluate_candidates(): supplies the
 * verified F17 t0-t3 bd/x24 pairs.  Default 0; this is never used by the
 * production apply path. */
#ifndef CLEANROOM_FIX_LO_DECISION_V2_GATE_TRUTH
#define CLEANROOM_FIX_LO_DECISION_V2_GATE_TRUTH 0
#endif
/* Huawei cost decay uses denom = 4*(x24+1), not the fixed 124 assumed by the
 * first skeleton pass.  Reverse-engineered from unidbg F17: t0-t3 -> 124,
 * t4-t5 -> 120, t6-t7 -> 112.  With this, t0-t3 den is bit-exact.  Default 0
 * so the pre-existing gate and the default SO stay untouched. */
#ifndef CLEANROOM_FIX_LO_COST_DENOM
#define CLEANROOM_FIX_LO_COST_DENOM 0
#endif
/* De-fixture step 1: replace the hardcoded F17 provider parameters with a
 * self-producing provider that derives bd/x24/tail_bd/simd_lb/scalar_idx from
 * BAND_480_LOW_BR and scalar_fb from the SF second difference.  Verified to
 * keep the cost num+den 16/16 bit-exact against the F17 dump.  Default 0 so
 * the shipped SO and the existing gate fixture stay untouched. */
#ifndef CLEANROOM_FIX_LO_PROVIDER_AUTO
#define CLEANROOM_FIX_LO_PROVIDER_AUTO 0
#endif
/* De-fixture step 2: apply the self-produced band-table decision (from
 * lrd_evaluate_auto, i.e. self-produced SF + self-produced params + Huawei
 * exact cost) in place of the fitted cost table selection.  Default 0; when
 * on it only overrides best_t before SF band division, leaving the SF packing
 * path and all downstream gain/quant state untouched. */
#ifndef CLEANROOM_FIX_LO_APPLY_AUTO
#define CLEANROOM_FIX_LO_APPLY_AUTO 0
#endif
/* Huawei low-rate band-table cost exactness (guarded, default 0).
 * CLEANROOM_FIX_LO_TAILFLAG_HW: tail flag = (bd_last > 100), per Huawei asm
 *   0x1d870 cmp w9,#0x64 / 0x1d878 cset w11,gt / 0x1d89c lsl w9,w9,w11.
 *   The old SF-comparison flag was wrong and cost ~20 num on td-fault frames.
 * CLEANROOM_FIX_LO_W9_DYNAMIC: extra-term weight w9 = clamp(8-|sf0-sf1|,0..8),
 *   per Huawei asm 0x1d4e4-0x1d524.  Old W9[table] constant was F17-overfit.
 * With both on + APPLY_AUTO, t1 96k 100/100 bit-exact (md5 bf95c9d6). */
#ifndef CLEANROOM_FIX_LO_TAILFLAG_HW
#define CLEANROOM_FIX_LO_TAILFLAG_HW 0
#endif
#ifndef CLEANROOM_FIX_LO_W9_DYNAMIC
#define CLEANROOM_FIX_LO_W9_DYNAMIC 0
#endif
/* Diagnostic trace: dump all 8 pass2 costs per frame for table analysis. */
#ifndef CLEANROOM_TRACE_COST_DETAIL
#define CLEANROOM_TRACE_COST_DETAIL 0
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
#define L2HC96_RATE_GOAL(st) ((st)->channels == 1 ? (st)->target_frame_bits - 7 : (st)->target_frame_bits / 2 - 4)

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
/* Huawei GetScaleFactor on 48k/N=480 uses floor(log2(peak)); C truncation
 * toward zero overestimates negative scale factors by 1, skewing both the
 * band-table cost and the CheckMS cost_lr/cost_ms comparison. */
#ifndef CLEANROOM_FIX_48K_SF_FLOOR
#define CLEANROOM_FIX_48K_SF_FLOOR 0
#endif
#if CLEANROOM_FIX_96K_PSY_THR_RUNTIME
/* Huawei UpdateBandIdAndSF@0x1da28 cost min-clamp: thr = min(0, 4 - br/100),
 * i.e. 0 for br<=499, -1 at 500..599, -2 at 600..699, ..., -5 at 900..996.
 * Verified by runtime hook and full 901-bitrate sweep (EXACT 377 -> 676/901). */
#define L2HC96_PSY_THR_OF(st) \
    (((st)->frame_samples == 960 || (st)->frame_samples == 480) ? \
        ((4 - L2HC_EFF_BR(st) / 100) > 0 ? 0 : (4 - L2HC_EFF_BR(st) / 100)) : \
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

#ifndef CLEANROOM_FIX_LO_RATE144
#define CLEANROOM_FIX_LO_RATE144 0
#endif

#ifndef CLEANROOM_FIX_LO_CHECKMS_EXACT
#define CLEANROOM_FIX_LO_CHECKMS_EXACT 0
#endif

/* Huawei w3=1 (80-bin bandwidth) low-rate frames use a 6-bit tighter
 * gain/frac goal than the generic target_frame_bits+33 reservoir target.
 * Guarded to N=960 / br<300 / !g_dual_wide / g_lo_w3==1 in joint_exact_goal. */
#ifndef CLEANROOM_FIX_LO_GOAL_W3
#define CLEANROOM_FIX_LO_GOAL_W3 0
#endif

/* Extend the N=960 low-rate (<300 kbps) gain/rough search to N=480.
 * Huawei L2hcEncoder routes both N=960 and N=480 low bitrates through the same
 * EncoderForCommon -> EncodeMDCT path with identical rough/exact goals. */
#ifndef CLEANROOM_FIX_LO_N480_GAIN
#define CLEANROOM_FIX_LO_N480_GAIN 0
#endif
#ifndef CLEANROOM_FIX_LO_N480_FLAG
#define CLEANROOM_FIX_LO_N480_FLAG 0
#endif
/* Machine-code faithful Huawei UpdatePsyQuantScaleQuater@0x17840 N=480
 * demotion: w[b]=(BD+2)*(-6*BD+4*(2*SF-prev-next)), budget=(sum W[BD>0]*frac)>>3,
 * spend W[best] per step; suppress the second tail-first demotion in
 * quantize_spectrum and route exact-bits through the low-rate SFRET path. */
#ifndef CLEANROOM_FIX_LO_DEM_HW480
#define CLEANROOM_FIX_LO_DEM_HW480 0
#endif
/* Huawei low-rate QuantMDCT@0x17be8 quantises the M/S spectrum
 * ((L+R)*0.25 / (L-R)*0.25) when ms_flag=1, not raw L/R*0.5. */
#ifndef CLEANROOM_FIX_LO_QUANT_MS
#define CLEANROOM_FIX_LO_QUANT_MS 0
#endif
/* Huawei N=480 low-rate Pack1TupThreeSign/Pack2TupTwoSign/Pack4TupOneSign
 * (0x21388 / 0x20f00 / 0x20b8c): inline sign masks + budget per pass. */
#ifndef CLEANROOM_FIX_LO_PACK_SIGN480
#define CLEANROOM_FIX_LO_PACK_SIGN480 0
#endif
/* Huawei N=480 low-rate SF/quantization spectrum is capped by the w3
 * bandwidth (80/160/280), not the full 480 bins. */
#ifndef CLEANROOM_FIX_LO_W3_MAXBIN480
#define CLEANROOM_FIX_LO_W3_MAXBIN480 0
#endif
/* Huawei UpdateBandIdAndSF@0x1d220 c1012=0 candidate band-table cost. */
#ifndef CLEANROOM_FIX_LO_C0_SEL480
#define CLEANROOM_FIX_LO_C0_SEL480 0
#endif
/* Huawei CheckMS for N=480 normal frame (cfg+0x1012 == 0): full 32-band
 * table uses all 480 bins; do not apply the low-rate w3/rate maxbin cap. */
#ifndef CLEANROOM_FIX_LO_CHECKMS_MAXBIN480
#define CLEANROOM_FIX_LO_CHECKMS_MAXBIN480 0
#endif
#ifndef CLEANROOM_FIX_LO_P4A_NEG7
#define CLEANROOM_FIX_LO_P4A_NEG7 0
#endif
#if CLEANROOM_FIX_LO_N480_GAIN
extern int g_lo_n480_active;
#if CLEANROOM_FIX_LO_N480_FLAG
extern int g_lo_n480_flag;
#define L2HC_EFF_BR(st) ((st)->channels > 0 ? ((st)->bitrate_kbps * 2) / (st)->channels : (st)->bitrate_kbps)

#define LO_GAIN_ACTIVE(st) (L2HC_EFF_BR(st) < 300 && ((st)->frame_samples == 960 || g_lo_n480_flag))
#else
#define L2HC_EFF_BR(st) ((st)->channels > 0 ? ((st)->bitrate_kbps * 2) / (st)->channels : (st)->bitrate_kbps)

#define LO_GAIN_ACTIVE(st) (L2HC_EFF_BR(st) < 300)
#endif
#else
#define L2HC_EFF_BR(st) ((st)->channels > 0 ? ((st)->bitrate_kbps * 2) / (st)->channels : (st)->bitrate_kbps)

#define LO_GAIN_ACTIVE(st) ((st)->frame_samples == 960 && L2HC_EFF_BR(st) < 300)
#endif
