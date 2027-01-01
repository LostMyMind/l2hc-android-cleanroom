/*
 * L2HC decoder legacy non-MDCT bitstream path (algorithms 0/2/3).
 * Independent C implementation matching reference decoder behavior.
 *
 * Developed by 极昼D.
 * SPDX-License-Identifier: MIT
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>

typedef uint16_t ushort; typedef uint32_t uint; typedef uint64_t ulong;
typedef uint8_t undefined; typedef uint16_t undefined2; typedef uint32_t undefined4; typedef uint64_t undefined8;
typedef int8_t undefined1; typedef int16_t undefined3; typedef int32_t undefined5; typedef int64_t undefined7;
typedef float undefined6;
typedef void code(void);
typedef struct { void *p0; void *p1; void *p2; void *p3; short s4; short s5; short s6; short pad; void *p8; } LegacyCtx;
static void mk_exc(unsigned char *st, void *a, void *b, void *c, void *d, void *e, short f) {
  memset(st,0,0x30);
  *(void **)(st+0)=a; *(void **)(st+8)=b; *(void **)(st+16)=c;
  *(void **)(st+24)=d; *(void **)(st+32)=e; *(short *)(st+40)=f;
}

static char g_tls[64];
static long tpidr_el0 = (long)(uintptr_t)g_tls;
void __stack_chk_fail();
void abort(void);
void *memset(void *, int, size_t);
double pow(double,double);
float sqrtf(float);
/* Legacy dequant pow(10, ...) factor cache. Keyed by the integer scale
 * value; the cached double is produced by the exact original expression, so
 * repeated coefficients keep the identical libm bit pattern. */
static inline double l2hc_legacy_pow10(int v) {
    enum { POW10_CACHE_MIN = -128, POW10_CACHE_MAX = 127 };
    static double cache[POW10_CACHE_MAX - POW10_CACHE_MIN + 1];
    static unsigned char valid[POW10_CACHE_MAX - POW10_CACHE_MIN + 1];
    if (v >= POW10_CACHE_MIN && v <= POW10_CACHE_MAX) {
        int idx = v - POW10_CACHE_MIN;
        if (!valid[idx]) {
            cache[idx] = pow(10.0, (double)((float)v + 0.5 + (float)v + 0.5 + 13.0) / 20.0);
            valid[idx] = 1;
        }
        return cache[idx];
    }
    return pow(10.0, (double)((float)v + 0.5 + (float)v + 0.5 + 13.0) / 20.0);
}
#define SQRT(x) sqrtf(x)
#define NEON_ext(a,b,c,d) (a)
static void sb_abort(void){ abort(); }
static void *SoftwareBreakpoint(int a, long b){ (void)a;(void)b; return (void*)sb_abort; }
#define CONCAT22(a,b) (((uint32_t)(uint16_t)(a)<<16) | (uint16_t)(b))
#define CONCAT24(a,b) (((uint64_t)(uint8_t)(a)<<32) | (uint32_t)(b))
#define CONCAT42(a,b) (((uint64_t)(uint32_t)(a)<<16) | (uint16_t)(b))
#define CONCAT44(a,b) (((uint64_t)(uint32_t)(a)<<32) | (uint32_t)(b))
#define CONCAT26(a,b) (((uint64_t)(uint16_t)(a)<<48) | (uint64_t)(b))
extern const unsigned char l2hc_ro_data_6ecc[0xbce];
extern const unsigned char l2hc_ro_data_8f00[0x5198];
extern const unsigned char l2hc_ro_data_fcb8[0x420];
static uint32_t g_q2val_bits = 0x3e2aaaabu;
#define DAT_00136680 (*(float*)&g_q2val_bits)
#define DAT_0010fcb8 (*(float*)((l2hc_ro_data_fcb8 + 0x0)))
#define DAT_0010fcbc (*(float*)((l2hc_ro_data_fcb8 + 0x4)))
#define DAT_0010fce0 (*(double*)((l2hc_ro_data_fcb8 + 0x28)))
#define DAT_0010fcf8 (*(double*)((l2hc_ro_data_fcb8 + 0x40)))
#define DAT_0010fd18 (*(double*)((l2hc_ro_data_fcb8 + 0x60)))
#define DAT_0010fdb0 (*(double*)((l2hc_ro_data_fcb8 + 0xf8)))
#define DAT_0010fde0 (*(double*)((l2hc_ro_data_fcb8 + 0x128)))
#define DAT_0010fe20 (*(double*)((l2hc_ro_data_fcb8 + 0x168)))
#define DAT_0010fe80 (*(double*)((l2hc_ro_data_fcb8 + 0x1c8)))
#define DAT_0010fff4 (*(float*)((l2hc_ro_data_fcb8 + 0x33c)))
#define DAT_00110004 (*(float*)((l2hc_ro_data_fcb8 + 0x34c)))
#define DAT_0011003c (*(uint32_t*)((l2hc_ro_data_fcb8 + 0x384)))
#define DAT_00110054 (*(float*)((l2hc_ro_data_fcb8 + 0x39c)))
#define DAT_00110238 (*(float*)((l2hc_ro_data_fcb8 + 0x580)))
#define DAT_001102b8 (*(float*)((l2hc_ro_data_fcb8 + 0x600)))
#define PTR_BIT_MASK_00134c98 ((l2hc_ro_data_8f00 + 0x0))
#define PTR_DIV_BY_16_00134ea8 ((l2hc_ro_data_8f00 + 0x288))
#define PTR_DIV_BY_64_00134e98 ((l2hc_ro_data_8f00 + 0x208))
#define PTR_HUFF_BITS_Q1_00134ea0 ((l2hc_ro_data_8f00 + 0x2a8))
#define PTR_HUF_CODE_ENV_INV_00134e90 ((l2hc_ro_data_6ecc + 0xaee))
#define PTR_HUF_CODE_INV_1_00134e88 ((l2hc_ro_data_6ecc + 0xb0e))
#define PTR_Q1_TABLE_00134e70 ((l2hc_ro_data_6ecc + 0x1d4))
#define PTR_Q2_TABLE_00134e78 ((l2hc_ro_data_6ecc + 0x216))
static const unsigned char *g_q2i_norm[7] = {(l2hc_ro_data_6ecc + 0x1b0),(l2hc_ro_data_6ecc + 0x1b0),(l2hc_ro_data_6ecc + 0x1b0),(l2hc_ro_data_6ecc + 0x144),(l2hc_ro_data_6ecc + 0xd8),(l2hc_ro_data_6ecc + 0x6c),(l2hc_ro_data_6ecc + 0x0)};
static const unsigned char *g_q2i_cur = l2hc_ro_data_6ecc;
#define PTR_Q2I_NORM6_00136688 g_q2i_cur
#define PTR_QMF_ALL_PASS_A0_00134ca0 ((l2hc_ro_data_6ecc + 0x5a0))
#define PTR_QMF_ALL_PASS_A1_00134ca8 ((l2hc_ro_data_6ecc + 0x5ac))
#define PTR_RES_LEFT_ID_120_00134d70 ((l2hc_ro_data_6ecc + 0x2d0))
#define PTR_RES_LEFT_ID_240_00134d68 ((l2hc_ro_data_6ecc + 0x3c0))
#define PTR_RES_LEFT_ID_60_00134d78 ((l2hc_ro_data_6ecc + 0x258))
static const unsigned char *g_huf_inv2[5] = {(l2hc_ro_data_6ecc + 0xb2e),(l2hc_ro_data_6ecc + 0xb4e),(l2hc_ro_data_6ecc + 0xb6e),(l2hc_ro_data_6ecc + 0xb8e),(l2hc_ro_data_6ecc + 0xbae)};
#define PTR_HUF_CODE_INV_2_00134a30 g_huf_inv2

void L2hcBitsToIndex(undefined2 *param_1,int *param_2,undefined2 *param_3,long param_4);
void L2hcInitDecIndex(void *param_1);
void L2hcInitDecRequiredState(long param_1,long param_2);
void L2hcOnlyDecoder(short *param_1,int *param_2,long param_3);
void L2hcOnlyDecToPCM(long param_1,undefined4 *param_2,long param_3);
void MixTimeFre(long param_1,undefined4 param_2);
void ExcBitsToIndex(LegacyCtx *c,undefined8 param_2,int *param_3,int *param_4);
void ExcPeakBitsToIndex(LegacyCtx *c,undefined8 param_2,long param_3,int *param_4);
void L2hcInitSvec(undefined2 *param_1,uint param_2,undefined2 param_3);
void L2hcUnpackQp(undefined8 param_1,undefined8 param_2,undefined2 *param_3,undefined2 *param_4,
                 int *param_5);
void LpcBitsToIndexHB(long param_1,undefined8 param_2,undefined8 param_3);
void LpcBitsToIndexLHB(long param_1,undefined8 param_2,undefined8 param_3);
void LpcBitsToIndexLLB(long param_1,undefined8 param_2,undefined8 param_3);
int UnPackResLeft(long param_1,ushort *param_2);
undefined2 UnpackBits16(undefined8 param_1,undefined4 param_2,undefined8 param_3);
undefined *
UnpackHuffTabIdx(short *param_1,undefined8 param_2,undefined8 param_3,undefined8 param_4);
void L2hcInitFvec(undefined4 param_1,undefined4 *param_2,uint param_3);
void L2hcDecHHB(ulong param_1,long param_2,long param_3);
void L2hcDecHLB(ulong param_1,long param_2,long param_3);
void L2hcDecLHB(long param_1,int *param_2,long param_3);
void L2hcDecLLB(long param_1,long param_2,long param_3);
void L2hcDeemphasizeFilter(float param_1,float *param_2,float *param_3,float *param_4,short param_5);
void L2hcPreemphasizeFilter
               (float param_1,float *param_2,float *param_3,float *param_4,undefined4 param_5);
void L2hcQmfSynthesis(long param_1,long param_2,ulong param_3,long param_4,long param_5);
void L2hcCopyFvec(long param_1,long param_2,short param_3);
void FUN_0012b338(long param_1,short param_2,ushort param_3);
undefined8 UnpackBits64(ulong *param_1,long param_2,uint param_3,uint *param_4);
void UnpackBitsHuffman(undefined2 *out,undefined *tab,undefined8 lvec,int *reader,int *bits);
void RcBitsToIndex(short *param_1,undefined2 *param_2,undefined8 param_3,undefined8 param_4,
                  int *param_5);
void L2hcDequantApplyGains(long param_1,long param_2,ushort param_3);
void L2hcDequantExcHHB(long param_1,long param_2,undefined8 param_3);
void L2hcDequantRcHHB(long param_1,long param_2,ushort param_3);
void L2hcPolesAzFilter(float *param_1,long param_2,long param_3,float *param_4,ulong param_5);
void L2hcRcToA(long param_1,long param_2,short param_3);
void L2hcDequantExcHLB(long param_1,long param_2,undefined8 param_3);
void L2hcDequantRcHLB(long param_1,long param_2,ushort param_3);
void L2hcDequantExcLHB(long param_1,long param_2,undefined8 param_3);
void L2hcDequantRcLHB(long param_1,float *param_2,ushort param_3);
void L2hcDequantExcLLB(long,long,long);
void L2hcDequantRcLLB(long param_1,float *param_2,ushort param_3);
void L2hcFastDecLTP(long param_1,ushort param_2,ushort param_3);
void L2hcQmfAllpass(float param_1,undefined8 param_2,undefined4 param_3,float *param_4,
                   float *param_5);
void L2HCDelayCompensateLEFT(float param_1,long param_2,ushort param_3,ushort param_4);
void UnfoldMDCT(float *param_1,long param_2,ushort param_3,short param_4,float *param_5);
float L2hcCorrFvec(long param_1,long param_2,short param_3);
void L2hcDequantExc(long param_1,long param_2,long param_3,long param_4,void *param_5);
void L2hcQequantOneRc(float *param_1,short param_2,short param_3);
void L2hcDequantLtpFast(long param_1,float *param_2,short *param_3);
void L2hcBitSetDec2(long param_1,undefined2 param_2,ushort param_3);
void L2hcDequantOneSample(float param_1,float *param_2,ushort param_3,ulong param_4,short param_5);
void L2hcPeakEnvelopDecoding(ulong param_1,float *param_2,short *param_3);
void L2hcSetQ1Prec(uint param_1);
void L2hcBitsToIndex(undefined2 *param_1,int *param_2,undefined2 *param_3,long param_4)

{
  undefined2 *puVar1;
  int *piVar2;
  int iVar3;
  long lVar4;
  undefined2 uVar5;
  short sVar6;
  int iVar7;
  ulong uVar8;
  undefined2 *puVar9;
  long lVar10;
  long lVar11;
  long lVar12;
  long lVar13;
  long local_118;
  long local_110;
  long local_108;
  long local_f8;
  undefined8 local_e0;
  undefined2 *local_d8;
  undefined8 local_d0;
  long local_c8;
  short local_c0;
  undefined4 local_be;
  undefined2 local_ba;
  undefined2 *local_b8;
  undefined4 local_b0;
  undefined2 local_ac;
  undefined4 local_a8;
  undefined2 local_a4;
  undefined4 local_a0;
  undefined2 local_9c;
  undefined4 local_98;
  undefined2 local_94;
  undefined4 local_90;
  undefined2 local_8c;
  undefined4 local_88;
  undefined2 local_84;
  undefined4 local_80;
  undefined2 local_7c;
  undefined4 local_78;
  undefined2 local_74;
  long local_70;
  
  lVar4 = tpidr_el0;
  local_70 = *(long *)(lVar4 + 0x28);
  *(undefined4 *)(param_1 + 0x18f0) = 0;
  iVar3 = *param_2;
  uVar5 = UnpackBits16(param_3,1,param_4);
  *param_1 = uVar5;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  uVar5 = UnpackBits16(param_3,1,param_4);
  param_1[1] = uVar5;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  sVar6 = UnpackBits16(param_3,1,param_4);
  param_1[2] = sVar6;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  if (sVar6 == 0) {
  uVar5 = UnpackBits16(param_3,1,param_4);
    param_1[3] = uVar5;
    *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  }
  if (0x15887 < iVar3) {
  sVar6 = UnpackBits16(param_3,1,param_4);
    param_1[4] = sVar6;
    *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
    if (sVar6 == 0) {
  uVar5 = UnpackBits16(param_3,1,param_4);
      param_1[5] = uVar5;
      *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
    }
  sVar6 = UnpackBits16(param_3,1,param_4);
    param_1[6] = sVar6;
    *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
    if (sVar6 == 0) {
  uVar5 = UnpackBits16(param_3,1,param_4);
      param_1[7] = uVar5;
      *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
    }
  }
  sVar6 = UnpackBits16(param_3,1,param_4);
  param_1[8] = sVar6;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  if (sVar6 == 0) {
  LpcBitsToIndexLLB(param_1,param_3,param_4);
  }
  piVar2 = (int *)(param_1 + 0x18f0);
  uVar5 = UnpackBits16(param_3,1,param_4);
  param_1[0x49] = uVar5;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  uVar5 = UnpackBits16(param_3,1,param_4);
  param_1[0x4a] = uVar5;
  *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 1;
  if (param_1[0x49] != 0) {
  uVar5 = UnpackBits16(param_3,3,param_4);
    param_1[0x4d] = uVar5;
    *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 3;
  uVar5 = UnpackBits16(param_3,8,param_4);
    param_1[0x4b] = uVar5;
    *(int *)(param_1 + 0x18f0) = *(int *)(param_1 + 0x18f0) + 8;
  }
  if (param_1[1] == 0) {
    uVar8 = 1;
LAB_0012d3b0:
    lVar10 = 0;
    lVar11 = 0xa2;
    do {
      if (lVar10 == 4) goto LAB_0012de30;
      local_d8 = (undefined2 *)((long)param_1 + lVar11);
      local_e0 = (long)param_1 + lVar10 + 0x9e;
      local_c0 = param_1[8];
      local_c8 = (long)param_1 + lVar10 + 0xb6;
      local_d0 = 0;
            local_ba = 0;
      local_be = 0;
      local_b8 = param_3;
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,(void*)local_b8}; ExcPeakBitsToIndex(&lc,param_4,param_2,piVar2);
      lVar10 = lVar10 + 2;
      lVar11 = lVar11 + 8;
    } while ((uVar8 & 0xffff) * 2 - lVar10 != 0);
  }
  else {
    uVar8 = (ulong)*(short *)(param_2 + 1);
    if (0 < *(short *)(param_2 + 1)) goto LAB_0012d3b0;
  }
  if (0 < *(short *)(param_2 + 1)) {
    lVar10 = 0;
    uVar8 = 0;
    lVar11 = 0x43b4;
    lVar12 = 0xbfa;
    lVar13 = 0x43b0;
    do {
      if (lVar10 == 0) {
LAB_0012d49c:
  L2hcUnpackQp(param_3,param_4,(long)param_1 + lVar13,(long)param_1 + lVar11,piVar2);
        if (lVar10 == 0x3c0) goto LAB_0012de30;
        sVar6 = *(short *)((long)param_1 + lVar11 + -4);
      }
      else {
  sVar6 = UnpackBits16(param_3,1,param_4);
        *piVar2 = *piVar2 + 1;
        if (sVar6 != 0) {
          if (uVar8 < 3) goto LAB_0012d49c;
          goto LAB_0012de30;
        }
        if (1 < (uVar8 | uVar8 - 1)) goto LAB_0012de30;
        puVar9 = (undefined2 *)((long)param_1 + lVar11);
        sVar6 = puVar9[-3];
        puVar9[-2] = sVar6;
        *puVar9 = puVar9[-1];
      }
      if (sVar6 < 1) {
        local_e0 = 0;
      }
      else {
  local_e0 = UnpackHuffTabIdx((long)param_1 + lVar12,param_3,param_4,piVar2);
        sVar6 = *(short *)((long)param_1 + lVar11 + -4);
      }
      local_d0 = (long)param_1 + lVar10 + 0x47a;
      local_d8 = (undefined2 *)((long)param_1 + lVar10 + 0xba);
      local_c8 = (long)param_1 + lVar10 + 0x83a;
      local_be = CONCAT22(*(undefined2 *)((long)param_2 + 0x12),
                          *(undefined2 *)((long)param_1 + lVar11));
      local_c0 = sVar6;
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,0}; ExcBitsToIndex(&lc,param_3,param_4,piVar2);
      uVar8 = uVar8 + 1;
      lVar10 = lVar10 + 0x1e0;
      lVar11 = lVar11 + 2;
      lVar12 = lVar12 + 2;
      lVar13 = lVar13 + 2;
    } while ((long)uVar8 < (long)*(short *)(param_2 + 1));
  }
  if (param_1[2] == 0) {
    if (param_1[8] == 0) {
  LpcBitsToIndexLHB(param_1,param_3,param_4);
    }
    if ((param_1[1] == 0) && (param_1[3] == 0)) {
      uVar8 = 1;
LAB_0012d5c8:
      lVar10 = 0;
      lVar11 = 0xfce;
      do {
        if (lVar10 == 4) goto LAB_0012de30;
        local_d8 = (undefined2 *)((long)param_1 + lVar11);
        local_e0 = (long)param_1 + lVar10 + 0xfca;
        local_c0 = param_1[8];
        local_c8 = (long)param_1 + lVar10 + 0xfe2;
        local_d0 = 0;
                local_ba = 0;
        local_be = 0;
        local_b8 = param_3;
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,(void*)local_b8}; ExcPeakBitsToIndex(&lc,param_4,param_2,piVar2);
        lVar10 = lVar10 + 2;
        lVar11 = lVar11 + 8;
      } while ((uVar8 & 0xffff) * 2 - lVar10 != 0);
    }
    else {
      uVar8 = (ulong)*(short *)(param_2 + 1);
      if (0 < *(short *)(param_2 + 1)) goto LAB_0012d5c8;
    }
    if ((param_1[3] == 0) && (0 < *(short *)(param_2 + 1))) {
      local_f8 = 0x4458;
      uVar8 = 0;
      lVar10 = 0x445c;
      lVar11 = 0xbfe;
      local_110 = 0x13a6;
      local_108 = 0xfe6;
      local_118 = 0x1766;
      do {
        if (uVar8 == 0) {
LAB_0012d6cc:
  L2hcUnpackQp(param_3,param_4,(long)param_1 + local_f8,(long)param_1 + lVar10,piVar2);
          if (uVar8 == 2) goto LAB_0012de30;
          sVar6 = *(short *)((long)param_1 + lVar10 + -4);
        }
        else {
  sVar6 = UnpackBits16(param_3,1,param_4);
          *piVar2 = *piVar2 + 1;
          if (sVar6 != 0) {
            if (uVar8 < 3) goto LAB_0012d6cc;
            goto LAB_0012de30;
          }
          if (1 < (uVar8 | uVar8 - 1)) goto LAB_0012de30;
          puVar9 = (undefined2 *)((long)param_1 + lVar10);
          sVar6 = puVar9[-3];
          puVar9[-2] = sVar6;
          *puVar9 = puVar9[-1];
        }
        if (sVar6 < 1) {
          local_e0 = 0;
          local_c0 = sVar6;
        }
        else {
  local_e0 = UnpackHuffTabIdx((long)param_1 + lVar11,param_3,param_4,piVar2);
          local_c0 = *(short *)((long)param_1 + lVar10 + -4);
        }
        local_d8 = (undefined2 *)((long)param_1 + local_108);
        local_d0 = (long)param_1 + local_110;
        local_c8 = (long)param_1 + local_118;
        local_be = CONCAT22(*(undefined2 *)((long)param_2 + 0x12),
                            *(undefined2 *)((long)param_1 + lVar10));
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,0}; ExcBitsToIndex(&lc,param_3,param_4,piVar2);
        uVar8 = uVar8 + 1;
        local_118 = local_118 + 0x1e0;
        lVar10 = lVar10 + 2;
        lVar11 = lVar11 + 2;
        local_f8 = local_f8 + 2;
        local_108 = local_108 + 0x1e0;
        local_110 = local_110 + 0x1e0;
      } while ((long)uVar8 < (long)*(short *)(param_2 + 1));
    }
  }
  if (iVar3 < 0x15888) goto LAB_0012dce4;
  if (param_1[8] == 0) {
  LpcBitsToIndexHB(param_1,param_3,param_4);
  }
  if (param_1[4] == 0) {
    sVar6 = param_1[5];
    if (param_1[1] == 0 && sVar6 == 0) {
      uVar8 = 1;
LAB_0012d850:
      lVar10 = 0;
      lVar11 = 0x1b2a;
      do {
        if (lVar10 == 4) goto LAB_0012de30;
        local_e0 = (long)param_1 + lVar10 + 0x1b26;
        local_d8 = (undefined2 *)((long)param_1 + lVar11);
        local_c0 = param_1[8];
        local_c8 = (long)param_1 + lVar10 + 0x1b3e;
        local_d0 = 0;
                local_ba = 0;
        local_be = 0;
        local_b8 = param_3;
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,(void*)local_b8}; ExcPeakBitsToIndex(&lc,param_4,param_2,piVar2);
        lVar10 = lVar10 + 2;
        lVar11 = lVar11 + 8;
      } while ((uVar8 & 0xffffffff) * 2 - lVar10 != 0);
    }
    else {
      uVar8 = (ulong)*(short *)(param_2 + 1);
      if (0 < (long)uVar8) goto LAB_0012d850;
    }
    if ((sVar6 == 0) && (0 < *(short *)(param_2 + 1))) {
      local_f8 = 0x44a0;
      uVar8 = 0;
      lVar10 = 0x44a4;
      lVar11 = 0xc02;
      local_110 = 0x1f02;
      local_108 = 0x1b42;
      local_118 = 0x22c2;
      do {
        if (uVar8 == 0) {
LAB_0012d964:
  L2hcUnpackQp(param_3,param_4,(long)param_1 + local_f8,(long)param_1 + lVar10,piVar2);
          if (uVar8 == 2) goto LAB_0012de30;
          sVar6 = *(short *)((long)param_1 + lVar10 + -4);
        }
        else {
  sVar6 = UnpackBits16(param_3,1,param_4);
          *piVar2 = *piVar2 + 1;
          if (sVar6 != 0) {
            if (uVar8 < 3) goto LAB_0012d964;
            goto LAB_0012de30;
          }
          if (1 < (uVar8 | uVar8 - 1)) goto LAB_0012de30;
          puVar9 = (undefined2 *)((long)param_1 + lVar10);
          sVar6 = puVar9[-3];
          puVar9[-2] = sVar6;
          *puVar9 = puVar9[-1];
        }
        if (sVar6 < 1) {
          local_e0 = 0;
          local_c0 = sVar6;
        }
        else {
  local_e0 = UnpackHuffTabIdx((long)param_1 + lVar11,param_3,param_4,piVar2);
          local_c0 = *(short *)((long)param_1 + lVar10 + -4);
        }
        local_d8 = (undefined2 *)((long)param_1 + local_108);
        local_d0 = (long)param_1 + local_110;
        local_c8 = (long)param_1 + local_118;
        local_be = CONCAT22(*(undefined2 *)((long)param_2 + 0x12),
                            *(undefined2 *)((long)param_1 + lVar10));
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,0}; ExcBitsToIndex(&lc,param_3,param_4,piVar2);
        uVar8 = uVar8 + 1;
        lVar10 = lVar10 + 2;
        lVar11 = lVar11 + 2;
        local_f8 = local_f8 + 2;
        local_108 = local_108 + 0x1e0;
        local_110 = local_110 + 0x1e0;
        local_118 = local_118 + 0x1e0;
      } while ((long)uVar8 < (long)*(short *)(param_2 + 1));
    }
  }
  if (param_1[6] != 0) goto LAB_0012dce4;
  sVar6 = param_1[7];
  if (param_1[1] == 0 && sVar6 == 0) {
    uVar8 = 1;
LAB_0012dab0:
    lVar10 = 0;
    puVar9 = param_1 + 0x1343;
    do {
      if (lVar10 == 4) goto LAB_0012de30;
      local_c0 = param_1[8];
      local_e0 = (long)param_1 + lVar10 + 0x2682;
      local_d0 = 0;
      local_c8 = (long)param_1 + lVar10 + 0x269a;
            local_ba = 0;
      local_be = 0;
      local_d8 = puVar9;
      local_b8 = param_3;
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,(void*)local_b8}; ExcPeakBitsToIndex(&lc,param_4,param_2,piVar2);
      lVar10 = lVar10 + 2;
      puVar9 = puVar9 + 4;
    } while ((uVar8 & 0xffffffff) * 2 - lVar10 != 0);
  }
  else {
    uVar8 = (ulong)*(short *)(param_2 + 1);
    if (0 < (long)uVar8) goto LAB_0012dab0;
  }
  if ((sVar6 == 0) && (0 < *(short *)(param_2 + 1))) {
    local_f8 = 0x44e8;
    uVar8 = 0;
    lVar10 = 0x44ec;
    lVar11 = 0xc06;
    local_110 = 0x2a5e;
    local_108 = 0x269e;
    local_118 = 0x2e1e;
    do {
      if (uVar8 == 0) {
LAB_0012dbd0:
  L2hcUnpackQp(param_3,param_4,(long)param_1 + local_f8,(long)param_1 + lVar10,piVar2);
        if (uVar8 == 2) goto LAB_0012de30;
        sVar6 = *(short *)((long)param_1 + lVar10 + -4);
      }
      else {
  sVar6 = UnpackBits16(param_3,1,param_4);
        *piVar2 = *piVar2 + 1;
        if (sVar6 != 0) {
          if (uVar8 < 3) goto LAB_0012dbd0;
          goto LAB_0012de30;
        }
        if (1 < (uVar8 | uVar8 - 1)) goto LAB_0012de30;
        puVar9 = (undefined2 *)((long)param_1 + lVar10);
        sVar6 = puVar9[-3];
        puVar9[-2] = sVar6;
        *puVar9 = puVar9[-1];
      }
      if (sVar6 < 1) {
        local_e0 = 0;
        local_c0 = sVar6;
      }
      else {
  local_e0 = UnpackHuffTabIdx((long)param_1 + lVar11,param_3,param_4,piVar2);
        local_c0 = *(short *)((long)param_1 + lVar10 + -4);
      }
      local_d8 = (undefined2 *)((long)param_1 + local_108);
      local_d0 = (long)param_1 + local_110;
      local_c8 = (long)param_1 + local_118;
      local_be = CONCAT22(*(undefined2 *)((long)param_2 + 0x12),
                          *(undefined2 *)((long)param_1 + lVar10));
  LegacyCtx lc = {(void*)local_e0,(void*)local_d8,(void*)local_d0,(void*)local_c8,local_c0,(short)(local_be & 0xffff),(short)((local_be >> 16) & 0xffff),0,0}; ExcBitsToIndex(&lc,param_3,param_4,piVar2);
      uVar8 = uVar8 + 1;
      lVar10 = lVar10 + 2;
      lVar11 = lVar11 + 2;
      local_f8 = local_f8 + 2;
      local_108 = local_108 + 0x1e0;
      local_110 = local_110 + 0x1e0;
      local_118 = local_118 + 0x1e0;
    } while ((long)uVar8 < (long)*(short *)(param_2 + 1));
  }
LAB_0012dce4:
  L2hcInitSvec(param_1 + 0x605,0x1e0,0);
  if (0 < param_2[0x3b] - *(int *)((char *)param_1 + 0x31e0)) {
    struct { uint16_t ch; uint16_t rows; uint32_t pad; void *lvec; void *reader; int32_t nbits; } rc;
    memset(&rc, 0, sizeof(rc));
    rc.ch = *(uint16_t *)((char *)param_2 + 4);
    rc.rows = *(uint16_t *)((char *)param_2 + 0x12);
    rc.lvec = param_3;
    rc.reader = (void *)param_4;
    rc.nbits = param_2[0x3b] - *(int *)((char *)param_1 + 0x31e0);
  iVar7 = UnPackResLeft((long)(param_1 + 0x605),(ushort *)&rc);
    *piVar2 = *piVar2 + iVar7;
  }
  sVar6 = *(short *)(param_2 + 1);
  if (0 < sVar6) {
    lVar10 = 0;
    lVar11 = 0;
    do {
      if (lVar11 == 2) goto LAB_0012de30;
      lVar12 = lVar11 + 1;
      param_1[lVar11 + 0x59] = *(undefined2 *)((long)param_1 + lVar10 + 0xa2);
      param_1[lVar11 + 0x7ef] = *(undefined2 *)((long)param_1 + lVar10 + 0xfce);
      sVar6 = *(short *)(param_2 + 1);
      lVar10 = lVar10 + 8;
      lVar11 = lVar12;
    } while (lVar12 < sVar6);
  }
  if ((0x15887 < iVar3) && (0 < sVar6)) {
    lVar10 = 0;
    puVar9 = param_1 + 0xd95;
    param_1 = param_1 + 0xd9d;
    do {
      if (lVar10 == 2) {
LAB_0012de30:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      lVar10 = lVar10 + 1;
      *param_1 = *puVar9;
      puVar1 = puVar9 + 0x5ae;
      puVar9 = puVar9 + 4;
      param_1[0x5ae] = *puVar1;
      param_1 = param_1 + 1;
    } while (lVar10 < *(short *)(param_2 + 1));
  }
  if (*(long *)(lVar4 + 0x28) != local_70) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcInitDecIndex(void *param_1)

{
  bool bVar1;
  bool bVar2;
  long lVar3;
  
  memset(param_1,0,0x9e);
  lVar3 = 0;
  bVar2 = true;
  do {
    bVar1 = bVar2;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x9e) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 8 + 0xa2,4,0);
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0xb2) = 0;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0xb6) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0xba,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x47a,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x83a,0xf0,0);
    lVar3 = 1;
    bVar2 = false;
  } while (bVar1);
  lVar3 = 0;
  *(undefined8 *)((long)param_1 + 0xc02) = 0;
  *(undefined8 *)((long)param_1 + 0xbfa) = 0;
  bVar2 = true;
  do {
    bVar1 = bVar2;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0xfca) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 8 + 0xfce,4,0);
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0xfde) = 0;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0xfe2) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0xfe6,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x13a6,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x1766,0xf0,0);
    lVar3 = 1;
    bVar2 = false;
  } while (bVar1);
  lVar3 = 0;
  bVar2 = true;
  do {
    bVar1 = bVar2;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x1b26) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 8 + 0x1b2a,4,0);
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x1b3a) = 0;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x1b3e) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x1b42,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x1f02,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x22c2,0xf0,0);
    lVar3 = 1;
    bVar2 = false;
  } while (bVar1);
  lVar3 = 0;
  bVar2 = true;
  do {
    bVar1 = bVar2;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x2682) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 8 + 0x2686,4,0);
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x2696) = 0;
    *(undefined2 *)((long)param_1 + lVar3 * 2 + 0x269a) = 0;
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x269e,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x2a5e,0xf0,0);
    L2hcInitSvec((long)param_1 + lVar3 * 0x1e0 + 0x2e1e,0xf0,0);
    lVar3 = 1;
    bVar2 = false;
  } while (bVar1);
  *(undefined4 *)((long)param_1 + 0x31e0) = 0;
  return;
}

void L2hcInitDecRequiredState(long param_1,long param_2)

{
  undefined4 *puVar1;
  undefined4 uVar2;
  long lVar3;
  long lVar4;
  long lVar5;
  long lVar6;
  long lVar7;
  long lVar8;
  long lVar9;
  long lVar10;
  long lVar11;
  long lVar12;
  
  uVar2 = DAT_0011003c;
  L2hcInitFvec(DAT_0011003c,param_2 + 0x31ec,0x10);
  L2hcInitFvec(uVar2,param_2 + 0x322c,8);
  L2hcInitFvec(uVar2,param_2 + 0x324c,4);
  L2hcInitFvec(uVar2,param_2 + 0x325c,4);
  if (0 < *(short *)(param_1 + 4)) {
    lVar3 = 0;
    do {
      if (lVar3 == 2) goto LAB_0012a27c;
      *(undefined2 *)(param_2 + 0x3274 + lVar3 * 2) = 0x21;
      *(undefined4 *)(param_2 + 0x3274 + lVar3 * 4 + -8) = 0;
      lVar3 = lVar3 + 1;
    } while (lVar3 < *(short *)(param_1 + 4));
  }
  *(undefined4 *)(param_2 + 0x3278) = 0x3f400000;
  if (0 < *(short *)(param_1 + 4)) {
    lVar3 = 0;
    lVar4 = 0x32fc;
    lVar5 = 0x327c;
    lVar8 = 0x43b8;
    lVar9 = 0x4480;
    lVar10 = 0x44c8;
    lVar11 = 0x3304;
    lVar12 = 0x44fc;
    lVar6 = 0x455c;
    lVar7 = 0x45bc;
    do {
      if (lVar3 == 2) goto LAB_0012a27c;
      puVar1 = (undefined4 *)(param_2 + lVar4);
      *puVar1 = 0;
      L2hcInitFvec(uVar2,param_2 + lVar5,0x10);
      L2hcInitFvec(uVar2,param_2 + lVar8,0x10);
      L2hcInitFvec(uVar2,param_2 + lVar9,4);
      L2hcInitFvec(uVar2,param_2 + lVar10,4);
      L2hcInitFvec(uVar2,param_2 + lVar11,0x211);
      L2hcInitFvec(uVar2,param_2 + lVar12,0xc);
      L2hcInitFvec(uVar2,param_2 + lVar6,0xc);
      L2hcInitFvec(uVar2,param_2 + lVar7,0xc);
      puVar1[0x4c8] = 0;
      puVar1[0x4ca] = 0;
      lVar3 = lVar3 + 1;
      lVar5 = lVar5 + 0x40;
      lVar4 = lVar4 + 4;
      lVar8 = lVar8 + 0x40;
      lVar9 = lVar9 + 0x10;
      lVar10 = lVar10 + 0x10;
      lVar11 = lVar11 + 0x844;
      lVar12 = lVar12 + 0x30;
      lVar6 = lVar6 + 0x30;
      lVar7 = lVar7 + 0x30;
    } while (lVar3 < *(short *)(param_1 + 4));
  }
  *(undefined4 *)(param_2 + 0x44f0) = 0;
  if (0 < *(short *)(param_1 + 4)) {
    lVar3 = 0;
    do {
      if (lVar3 == 2) {
LAB_0012a27c:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      *(undefined4 *)(param_2 + 0x44f4 + lVar3 * 4) = 0;
      lVar3 = lVar3 + 1;
    } while (lVar3 < *(short *)(param_1 + 4));
  }
  return;
}

void L2hcOnlyDecoder(short *param_1,int *param_2,long param_3)

{
  long lVar1;
  int iVar2;
  undefined2 uVar3;
  ushort uVar4;
  ushort uVar5;
  ushort uVar6;
  float fPre;
  ulong uVar8;
  ulong uVar9;
  long lVar10;
  ulong uVar11;
  long lVar12;
  short *psVar13;
  
  uVar3 = *(undefined2 *)((long)param_2 + 0xe);
  uVar4 = *(ushort *)(param_2 + 1);
  uVar9 = (ulong)uVar4;
  uVar5 = *(ushort *)((long)param_2 + 0x12);
  iVar2 = *param_2;
  uVar6 = *(ushort *)(param_2 + 4);
  uVar8 = (ulong)uVar6;
  L2hcDecLLB(param_1,param_2,param_3); L2hcDecLHB(param_1,param_2,param_3); if (0x15887 < iVar2) {
    L2hcDecHLB(param_1,param_2,param_3); L2hcDecHHB(param_1,param_2,param_3); }
  fPre = 0.0f;
  if (*param_1 != 0) {
    fPre = 0.5f;
  }
  *(float *)(param_1 + 0x2278) = fPre;
  if (0 < (short)uVar4) {
    lVar10 = 0;
    lVar12 = param_3;
    do {
      if (lVar10 == 0xc) goto LAB_0012ae98;
      L2hcPreemphasizeFilter
                (*(float *)(param_1 + 0x2278),(float*)lVar12,(float*)lVar12,(float*)((long)param_1 + lVar10 + 0x44f4),
                 uVar5);
      
      lVar10 = lVar10 + 4;
      lVar12 = lVar12 + 0xf00;
    } while (uVar9 * 4 - lVar10 != 0);
    if (0 < (short)uVar4) {
      psVar13 = param_1 + 0x227e;
      lVar10 = 0;
      uVar11 = 0;
      do {
        if ((0x3c0 < uVar5) || (1 < uVar11)) goto LAB_0012ae98;
        lVar12 = param_3 + lVar10;
        L2hcQmfSynthesis(lVar12,param_3 + (ulong)uVar5 * 4 + lVar10,uVar5,lVar12,psVar13 + 0x30);
        
        if (0x15887 < iVar2) {
          if (0x3c0 < uVar6 || 0x3c0 < (ushort)(uVar6 + uVar5)) goto LAB_0012ae98;
          lVar1 = param_3 + uVar8 * 4 + lVar10;
          L2hcQmfSynthesis(param_3 + (ulong)(ushort)(uVar6 + uVar5) * 4 + lVar10,lVar1,uVar5,lVar1,
                           psVar13 + 0x60);
          L2hcQmfSynthesis(lVar12,lVar1,uVar8,lVar12,psVar13);
        }
        lVar10 = lVar10 + 0xf00;
        uVar11 = uVar11 + 1;
        psVar13 = psVar13 + 0x18;
      } while (uVar9 * 0xf00 - lVar10 != 0);
    }
  }
  if (iVar2 < 0x15888) {
    if (0 < (short)uVar4) {
      lVar10 = 0;
      do {
        if (lVar10 == 0xc) goto LAB_0012ae98;
        L2hcDeemphasizeFilter(DAT_0010fff4,(float*)param_3,(float*)param_3,(float*)((long)param_1 + lVar10 + 0x4624),uVar8);
        
        lVar10 = lVar10 + 4;
        param_3 = param_3 + 0xf00;
      } while (uVar9 * 4 - lVar10 != 0);
    }
  }
  else if (0 < (short)uVar4) {
    lVar10 = 0;
    do {
      if (lVar10 == 0xc) {
LAB_0012ae98:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      L2hcDeemphasizeFilter(DAT_00110004,(float*)param_3,(float*)param_3,(float*)((long)param_1 + lVar10 + 0x461c),uVar3);
      lVar10 = lVar10 + 4;
      param_3 = param_3 + 0xf00;
    } while (uVar9 * 4 - lVar10 != 0);
  }
  return;
}

void L2hcOnlyDecToPCM(long param_1,undefined4 *param_2,long param_3)

{
  uint uVar1;
  ushort uVar2;
  short sVar3;
  long lVar4;
  ulong uVar5;
  ulong uVar6;
  
  sVar3 = *(short *)(param_1 + 4);
  uVar2 = *(ushort *)(param_1 + 8);
  uVar5 = (ulong)uVar2;
  if (sVar3 == 1) {
    if (uVar2 < 0xf02) {
      L2hcCopyFvec(param_3,param_2 + (uVar2 >> 1),uVar5);
      return;
    }
  }
  else if (*(short *)(param_1 + 0x102) == 0) {
    if (uVar2 < 0xf02) {
      L2hcCopyFvec(param_3,param_2 + (uVar2 >> 1),uVar5);
      if (uVar2 == 0) {
        return;
      }
      lVar4 = uVar5 << 1;
      do {
        lVar4 = lVar4 + -1;
        param_2[0x780] = *param_2;
        param_2 = param_2 + 1;
      } while (lVar4 != 0);
      return;
    }
  }
  else if (*(short *)(param_1 + 0x102) == 1) {
    if (uVar2 < 0xf02) {
      L2hcCopyFvec(param_3 + 0xf00,param_2 + (ulong)(uVar2 >> 1) + 0x780,uVar5);
      if (uVar2 != 0) {
        lVar4 = uVar5 << 1;
        do {
          lVar4 = lVar4 + -1;
          *param_2 = param_2[0x780];
          param_2 = param_2 + 1;
        } while (lVar4 != 0);
      }
      return;
    }
  }
  else {
    if (sVar3 < 1) {
      return;
    }
    if (uVar2 < 0xf02) {
      uVar6 = 0;
      do {
        L2hcCopyFvec(param_3 + uVar6 * 0xf00,param_2 + uVar6 * 0x780 + (uVar5 >> 1),uVar5);
        uVar1 = (int)uVar6 + 1;
        if ((int)sVar3 <= (int)(uVar1 & 0xffff)) {
          return;
        }
        uVar5 = (ulong)*(ushort *)(param_1 + 8);
        uVar6 = (ulong)uVar1 & 0xffff;
      } while (*(ushort *)(param_1 + 8) < 0xf02);
    }
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void MixTimeFre(long param_1,undefined4 param_2)

{
  ushort uVar1;
  short sVar2;
  ulong uVar3;
  undefined4 *puVar4;
  uint uVar5;
  
  sVar2 = *(short *)(param_1 + 0x1c);
  if (sVar2 != 1) {
    uVar1 = *(ushort *)(param_1 + 0x20);
    if (*(short *)(param_1 + 0x11a) == 0) {
      FUN_0012b338(param_1,param_2,0);
      uVar3 = (ulong)uVar1 << 1;
      if ((uVar3 & 0xfffe) != 0) {
        uVar3 = uVar3 & 0xffff;
        puVar4 = (undefined4 *)(param_1 + 0xa3a4);
        do {
          uVar3 = uVar3 - 1;
          puVar4[0x780] = *puVar4;
          puVar4 = puVar4 + 1;
        } while (uVar3 != 0);
      }
    }
    else if (*(short *)(param_1 + 0x11a) == 1) {
      FUN_0012b338(param_1,param_2,1);
      uVar3 = (ulong)uVar1 << 1;
      if ((uVar3 & 0xfffe) != 0) {
        uVar3 = uVar3 & 0xffff;
        puVar4 = (undefined4 *)(param_1 + 0xa3a4);
        do {
          uVar3 = uVar3 - 1;
          *puVar4 = puVar4[0x780];
          puVar4 = puVar4 + 1;
        } while (uVar3 != 0);
      }
    }
    else if (0 < sVar2) {
      uVar5 = 0;
      do {
        FUN_0012b338(param_1,param_2,uVar5);
        uVar5 = uVar5 + 1;
      } while ((int)(uVar5 & 0xffff) < (int)sVar2);
    }
    return;
  }
  FUN_0012b338(param_1,param_2,0);
  return;
}

void ExcBitsToIndex(LegacyCtx *c,undefined8 param_2,int *param_3,int *param_4)

{
  ushort *puVar1;
  ulong uVar2;
  ushort uVar3;
  ushort uVar4;
  short sVar5;
  short sVar6;
  uint uVar7;
  int iVar8;
  long lVar9;
  int iVar10;
  undefined *puVar11;
  short sVar12;
  int iVar13;
  int iVar14;
  int iVar15;
  int iVar16;
  short sVar17;
  uint uVar18;
  ulong uVar19;
  ulong uVar20;
  short sVar21;
  uint uVar22;
  ulong uVar23;
  short sVar24;
  short sVar25;
  int iVar26;
  short sVar27;
  undefined8 uVar28;
  undefined8 uVar29;
  long lVar30;
  long lVar31;
  long lVar32;
  long lVar33;
  undefined8 local_78;
  ulong local_70;
  long local_68;
  
  puVar11 = PTR_HUFF_BITS_Q1_00134ea0;
  lVar9 = tpidr_el0;
  local_68 = *(long *)(lVar9 + 0x28);
  uVar3 = (ushort)c->s4;
  lVar32 = (long)c->p1;
  lVar31 = (long)c->p3;
  uVar4 = (ushort)c->s5;
  sVar5 = c->s6;
  iVar14 = (int)sVar5;
  if (0 < (short)uVar3) {
    uVar23 = (ulong)uVar3 - 3;
    if (4 < uVar23) goto LAB_0012cf6c;
    lVar33 = (long)c->p0;
    lVar30 = (long)c->p2;
    sVar21 = *(short *)(PTR_DIV_BY_64_00134e98 + 8);
    sVar27 = 0x41 - uVar3;
    iVar26 = 0;
    if (sVar21 != 0) {
      iVar26 = iVar14 / (int)sVar21;
    }
    if (iVar26 * 0x10000 < 1) {
      sVar25 = 0;
    }
    else {
      iVar15 = *param_3;
      iVar16 = param_3[1];
      sVar24 = 0;
      sVar25 = 0;
      iVar8 = (int)(short)(sVar21 * 5);
      do {
        local_78 = CONCAT44(iVar16,iVar15);
        UnpackBits64(&local_70,param_2,iVar8,&local_78);
        local_70 = local_70 << ((ulong)(0x40 - (int)(short)(sVar21 * 5)) & 0x3f);
        if (iVar8 < 1) {
          sVar12 = 0;
        }
        else {
          iVar16 = 0;
          sVar12 = 0;
          do {
            uVar19 = local_70 >> ((long)sVar27 & 0x3fU);
            if (uVar19 == 0) {
              sVar17 = 0x40;
            }
            else {
              uVar20 = 0;
              do {
                uVar2 = uVar20 + 1;
                if (0x3e < uVar20) break;
                uVar19 = uVar19 >> 1;
                uVar20 = uVar2;
              } while (uVar19 != 0);
              sVar17 = 0x40 - (short)uVar2;
            }
            sVar6 = *(short *)(puVar11 + (long)(short)(sVar17 - sVar27) * 2 + uVar23 * 0xc);
            *(undefined2 *)(lVar30 + (long)sVar25 * 2) =
                 *(undefined2 *)(lVar33 + (long)(short)(sVar17 - sVar27) * 2);
            iVar16 = (int)(short)((short)iVar16 + 5);
            sVar12 = sVar6 + sVar12;
            local_70 = local_70 << ((long)sVar6 & 0x3fU);
            sVar25 = sVar25 + 1;
          } while (iVar16 < iVar8);
        }
        sVar24 = sVar24 + 1;
        *param_4 = *param_4 + (int)sVar12;
        iVar15 = *param_3 - (int)sVar12;
        uVar22 = iVar15 + 0x40;
        iVar16 = param_3[1] - (iVar15 >> 0x1f);
        uVar18 = iVar15 + 0x7f;
        if (-1 < (int)uVar22) {
          uVar18 = uVar22;
        }
        iVar15 = uVar22 - (uVar18 & 0xffffffc0);
        *param_3 = iVar15;
        param_3[1] = iVar16;
      } while (sVar24 < (short)iVar26);
    }
    if (sVar25 < iVar14) {
      iVar26 = (int)(short)((sVar5 - sVar25) * 5);
      local_78 = *(undefined8 *)param_3;
      UnpackBits64(&local_70,param_2,iVar26,&local_78);
  puVar11 = PTR_HUFF_BITS_Q1_00134ea0;
      local_70 = local_70 << ((ulong)(uint)-iVar26 & 0x3f);
      if (iVar26 < 1) {
        iVar16 = 0;
      }
      else {
        iVar15 = 0;
        iVar16 = 0;
        do {
          uVar19 = local_70 >> ((long)sVar27 & 0x3fU);
          if (uVar19 == 0) {
            sVar21 = 0x40;
          }
          else {
            uVar20 = 0;
            do {
              uVar2 = uVar20 + 1;
              if (0x3e < uVar20) break;
              uVar19 = uVar19 >> 1;
              uVar20 = uVar2;
            } while (uVar19 != 0);
            sVar21 = 0x40 - (short)uVar2;
          }
          sVar24 = *(short *)(puVar11 + (long)(short)(sVar21 - sVar27) * 2 + uVar23 * 0xc);
          *(undefined2 *)(lVar30 + (long)sVar25 * 2) =
               *(undefined2 *)(lVar33 + (long)(short)(sVar21 - sVar27) * 2);
          iVar15 = (int)(short)((short)iVar15 + 5);
          sVar25 = sVar25 + 1;
          local_70 = local_70 << ((long)sVar24 & 0x3fU);
          iVar16 = (int)(short)((short)iVar16 + sVar24);
        } while (iVar15 < iVar26);
      }
      *param_4 = *param_4 + iVar16;
      iVar16 = *param_3 - iVar16;
      uVar22 = iVar16 + 0x40;
      uVar18 = iVar16 + 0x7f;
      if (-1 < (int)uVar22) {
        uVar18 = uVar22;
      }
      *param_3 = uVar22 - (uVar18 & 0xffffffc0);
      param_3[1] = param_3[1] - (iVar16 >> 0x1f);
    }
  }
  if (sVar5 < 0x40) {
    sVar21 = 0;
  }
  else {
    sVar27 = 0;
    sVar21 = 0;
    uVar28 = *(undefined8 *)(PTR_BIT_MASK_00134c98 + 0x80);
    uVar29 = *(undefined8 *)(PTR_BIT_MASK_00134c98 + 8);
    do {
      UnpackBits64(&local_70,param_2,0x40,param_3);
      uVar22 = 0xf;
      uVar18 = (uint)uVar28;
      do {
        sVar25 = sVar21;
        puVar1 = (ushort *)(lVar32 + (long)sVar25 * 2);
        uVar3 = (ushort)uVar29;
        *puVar1 = uVar3 & (ushort)(((ushort)(local_70 >> 0x30) & uVar18) >> (ulong)(uVar22 & 0x1f));
        puVar1[0x10] = uVar3 & (ushort)(((uint)(local_70 >> 0x20) & uVar18 & 0xffff) >>
                                       (ulong)(uVar22 & 0x1f));
        puVar1[0x20] = uVar3 & (ushort)((uVar18 & (uint)local_70 >> 0x10) >> (ulong)(uVar22 & 0x1f))
        ;
        uVar7 = uVar22 & 0x1f;
        uVar22 = uVar22 - 1;
        puVar1[0x30] = uVar3 & (ushort)((uVar18 & (uint)local_70 & 0xffff) >> (ulong)uVar7);
        sVar21 = sVar25 + 1;
      } while (uVar22 != 0xffffffff);
      sVar27 = sVar27 + 1;
      sVar21 = sVar25 + 0x31;
    } while (sVar27 < sVar5 >> 6);
  }
  sVar27 = sVar21;
  if (sVar21 < sVar5) {
    uVar22 = (uint)(short)(sVar5 - sVar21);
    UnpackBits64(&local_70,param_2,(ulong)uVar22,param_3);
    if (0 < (int)uVar22) {
      uVar23 = (ulong)uVar22 & 0xffff;
      uVar28 = *(undefined8 *)(PTR_BIT_MASK_00134c98 + 8);
      do {
        uVar22 = uVar22 - 1;
        lVar30 = (long)sVar21;
        sVar21 = sVar21 + 1;
        uVar23 = uVar23 - 1;
        *(ushort *)(lVar32 + lVar30 * 2) =
             (ushort)(local_70 >> ((ulong)uVar22 & 0x3f)) & (ushort)uVar28;
        sVar27 = sVar5;
      } while (uVar23 != 0);
    }
  }
  *param_4 = *param_4 + (int)sVar27;
  if (0 < (short)uVar4) {
    uVar22 = (int)(short)uVar4 - 1;
    if (0xf < uVar22) {
LAB_0012cf6c:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    sVar21 = *(short *)(PTR_DIV_BY_16_00134ea8 + (ulong)uVar22 * 2);
    iVar26 = sVar21 * 4;
    iVar16 = 0;
    if (iVar26 != 0) {
      iVar16 = iVar14 / iVar26;
    }
    iVar15 = (int)(short)uVar4;
    if (iVar16 * 0x10000 < 1) {
      iVar26 = 0;
    }
    else {
      iVar26 = (short)uVar4 * iVar26;
      uVar22 = iVar26 * 0x10000 >> 0x12;
      sVar25 = (short)iVar26;
      iVar8 = (int)sVar25;
      iVar10 = sVar21 * 3;
      sVar27 = 0;
      iVar26 = 0;
      do {
        UnpackBits64(&local_70,param_2,iVar8,param_3);
        if (0x40 < (uVar22 & 0xffff)) goto LAB_0012cf6c;
        if (0 < iVar8) {
          if (0x40 < uVar4) goto LAB_0012cf6c;
          iVar13 = 0;
          uVar18 = (uint)*(undefined8 *)(PTR_BIT_MASK_00134c98 + ((ulong)uVar22 & 0xffff) * 8);
          uVar28 = *(undefined8 *)(PTR_BIT_MASK_00134c98 + (ulong)uVar4 * 8);
          do {
            uVar7 = (uVar22 - iVar13) - iVar15;
            sVar24 = (short)iVar26;
            uVar3 = (ushort)uVar28;
            *(ushort *)(lVar31 + (long)sVar24 * 2) =
                 uVar3 & (ushort)((uVar18 & (uint)(local_70 >>
                                                  ((long)(short)((sVar25 >> 2) * 3) & 0x3fU)) &
                                  0xffff) >> (ulong)(uVar7 & 0x1f));
            *(ushort *)(lVar31 + (long)((int)sVar21 + (int)sVar24) * 2) =
                 uVar3 & (ushort)((uVar18 & (uint)(local_70 >> ((ulong)(uint)(iVar8 >> 1) & 0x3f)) &
                                  0xffff) >> (ulong)(uVar7 & 0x1f));
            iVar13 = (int)(short)((short)iVar13 + uVar4);
            *(ushort *)(lVar31 + (long)((int)(short)((int)sVar21 << 1) + (int)sVar24) * 2) =
                 uVar3 & (ushort)((uVar18 & (uint)(local_70 >> ((ulong)uVar22 & 0x3f)) & 0xffff) >>
                                 (ulong)(uVar7 & 0x1f));
            iVar26 = iVar26 + 1;
            *(ushort *)(lVar31 + (long)((int)(short)iVar10 + (int)sVar24) * 2) =
                 uVar3 & (ushort)((uVar18 & (uint)local_70 & 0xffff) >> (ulong)(uVar7 & 0x1f));
          } while (iVar13 < (int)uVar22);
        }
        sVar27 = sVar27 + 1;
        iVar26 = iVar26 + iVar10;
      } while (sVar27 < (short)iVar16);
    }
    sVar21 = (short)iVar26;
    if (sVar21 < iVar14) {
      iVar14 = (int)(short)((sVar5 - sVar21) * uVar4);
      UnpackBits64(&local_70,param_2,iVar14,param_3);
      if (0 < iVar14) {
        if (0x40 < uVar4) goto LAB_0012cf6c;
        iVar16 = 0;
        uVar28 = *(undefined8 *)(PTR_BIT_MASK_00134c98 + (ulong)uVar4 * 8);
        do {
          uVar22 = (iVar14 - iVar15) - iVar16;
          iVar16 = (int)(short)((short)iVar16 + uVar4);
          sVar5 = (short)iVar26;
          iVar26 = iVar26 + 1;
          sVar21 = (short)iVar26;
          *(ushort *)(lVar31 + (long)sVar5 * 2) =
               (ushort)(local_70 >> ((ulong)uVar22 & 0x3f)) & (ushort)uVar28;
        } while (iVar16 < iVar14);
      }
    }
    *param_4 = *param_4 + sVar21 * iVar15;
  }
  if (*(long *)(lVar9 + 0x28) != local_68) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void ExcPeakBitsToIndex(LegacyCtx *c,undefined8 param_2,long param_3,int *param_4)

{
  ushort *puVar1;
  short *psVar2;
  short sVar3;
  uint uVar4;
  long lVar5;
  undefined *puVar6;
  short sVar7;
  ushort uVar8;
  short sVar9;
  short sVar10;
  int iVar11;
  short *psVar12;
  short sVar13;
  undefined8 uVar14;
  ulong uVar15;
  short *local_a0;
  undefined2 local_98;
  undefined4 local_96;
  undefined2 local_92;
  undefined *local_90;
  undefined8 uStack_88;
  short local_7c [2];
  undefined4 local_78;
  undefined2 local_74;
  undefined4 local_70;
  undefined2 local_6c;
  long local_68;
  
  lVar5 = tpidr_el0;
  local_68 = *(long *)(lVar5 + 0x28);
  sVar3 = *(short *)(param_3 + 0x12);
  psVar12 = (short *)c->p3;
  puVar1 = (ushort *)c->p0;
  psVar2 = (short *)c->p1;
  sVar10 = (short)(uintptr_t)c->p2;
  sVar9 = c->s4;
  uVar14 = (undefined8)c->p8;
  uVar4 = (int)sVar3 - 0x3c;
  if (uVar4 < 0x3c) {
    *puVar1 = 0;
  }
  else {
    iVar11 = (int)sVar3 / 0x3c - 1;
    sVar7 = 1;
    do {
      sVar13 = sVar7;
      iVar11 = (iVar11 << 0x10) >> 0x11;
      sVar7 = sVar13 + 1;
    } while (iVar11 != 0);
    uVar8 = UnpackBits16(uVar14,(int)sVar13,param_2);
    *puVar1 = uVar8;
    *param_4 = *param_4 + (int)sVar13;
  }
  if ((sVar9 == 0) || (0x3b < (uVar4 & 0xffff))) {
    sVar10 = UnpackBits16(uVar14,6,param_2);
    psVar2[(short)*puVar1] = sVar10;
    *param_4 = *param_4 + 6;
  }
  else {
    sVar9 = UnpackBits16(uVar14,1,param_2);
    local_90 = PTR_HUF_CODE_INV_1_00134e88;
    *param_4 = *param_4 + 1;
    local_a0 = local_7c;
    local_98 = 0;
    local_96 = local_70;
    local_92 = local_6c;
    uStack_88 = uVar14;
    UnpackBitsHuffman((undefined2*)local_7c, PTR_HUF_CODE_INV_1_00134e88, uVar14, param_2, param_4);
    local_7c[0] = sVar9 + local_7c[0] * 2;
    if (0 < local_7c[0]) {
      sVar9 = UnpackBits16(uVar14,1,param_2);
      *psVar12 = sVar9;
      *param_4 = *param_4 + 1;
      if (*psVar12 != 0) {
        local_7c[0] = -local_7c[0];
      }
    }
    *psVar2 = local_7c[0] + sVar10;
  }
  puVar6 = PTR_HUF_CODE_ENV_INV_00134e90;
  if (0x77 < sVar3) {
    uVar15 = 0;
    do {
      if (uVar15 != *puVar1) {
        local_98 = 0;
        local_92 = local_74;
        local_96 = local_78;
        local_90 = puVar6;
        local_a0 = local_7c;
        uStack_88 = uVar14;
        UnpackBitsHuffman((undefined2*)local_7c, puVar6, uVar14, param_2, param_4);
        psVar2[uVar15] = psVar2[(short)*puVar1] - local_7c[0];
      }
      uVar15 = uVar15 + 1;
    } while (((ulong)(uint)((int)sVar3 / 0x3c) & 0xffff) != uVar15);
  }
  if (*(long *)(lVar5 + 0x28) == local_68) {
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void L2hcInitSvec(undefined2 *param_1,uint param_2,undefined2 param_3)

{
  ulong uVar1;
  
  if (0 < (int)param_2) {
    uVar1 = (ulong)param_2;
    do {
      uVar1 = uVar1 - 1;
      *param_1 = param_3;
      param_1 = param_1 + 1;
    } while (uVar1 != 0);
  }
  return;
}

void L2hcUnpackQp(undefined8 param_1,undefined8 param_2,undefined2 *param_3,undefined2 *param_4,
                 int *param_5)

{
  ulong uVar1;
  undefined2 uVar2;
  short sVar3;
  
  sVar3 = UnpackBits16(param_1,5,param_2);
  uVar1 = (long)sVar3 + 1;
  *param_5 = *param_5 + 5;
  if (uVar1 < 0x21) {
    uVar2 = *(undefined2 *)(PTR_Q2_TABLE_00134e78 + uVar1 * 2);
    *param_3 = *(undefined2 *)(PTR_Q1_TABLE_00134e70 + uVar1 * 2);
    *param_4 = uVar2;
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void LpcBitsToIndexHB(long param_1,undefined8 param_2,undefined8 param_3)

{
  long lVar1;
  if (*(short *)(param_1 + 8) == 0) {
    lVar1 = -0x10;
    do {
      RcBitsToIndex(param_1 + lVar1 + 0x82,param_1 + lVar1 + 0x84,param_2,param_3,param_1 + 0x31e0);
      lVar1 = lVar1 + 4;
    } while (lVar1 != 0);
  }
  if (*(short *)(param_1 + 0xc) == 0) {
    lVar1 = -0x10;
    do {
      RcBitsToIndex(param_1 + lVar1 + 0x92,param_1 + lVar1 + 0x94,param_2,param_3,param_1 + 0x31e0);
      lVar1 = lVar1 + 4;
    } while (lVar1 != 0);
  }
  return;
}

void LpcBitsToIndexLHB(long param_1,undefined8 param_2,undefined8 param_3)

{
  ushort uVar1;
  undefined2 uVar2;
  int iVar3;
  long lVar4;
  
  uVar1 = UnpackBits16(param_2,4,param_3);
  iVar3 = 3;
  *(ushort *)(param_1 + 0x52) = uVar1;
  *(int *)(param_1 + 0x31e0) = *(int *)(param_1 + 0x31e0) + 4;
  if (uVar1 < 0xe) {
    if (uVar1 != 0) {
      if (uVar1 != 1) goto LAB_0012c52c;
LAB_0012c554:
      iVar3 = 2;
    }
  }
  else if (uVar1 != 0xf) {
    if (uVar1 == 0xe) goto LAB_0012c554;
LAB_0012c52c:
    if ((ushort)(uVar1 - 5) < 6) goto LAB_0012c578;
    iVar3 = 1;
  }
  uVar2 = UnpackBits16(param_2,iVar3,param_3);
  *(undefined2 *)(param_1 + 0x54) = uVar2;
  *(int *)(param_1 + 0x31e0) = *(int *)(param_1 + 0x31e0) + iVar3;
LAB_0012c578:
  lVar4 = -0x1c;
  do {
    RcBitsToIndex(param_1 + lVar4 + 0x72,param_1 + lVar4 + 0x74,param_2,param_3,param_1 + 0x31e0);
    lVar4 = lVar4 + 4;
  } while (lVar4 != 0);
  return;
}

void LpcBitsToIndexLLB(long param_1,undefined8 param_2,undefined8 param_3)

{
  long lVar1;
  undefined2 uVar2;
  uint uVar3;
  int iVar4;
  long lVar5;
  long local_68;
  undefined2 local_60;
  undefined *local_58;
  undefined8 uStack_50;
  long local_48;
  
  lVar1 = tpidr_el0;
  local_48 = *(long *)(lVar1 + 0x28);
  local_68 = param_1 + 0x12;
  local_58 = PTR_HUF_CODE_INV_1_00134e88;
  local_60 = 0;
  uStack_50 = param_2;
  UnpackBitsHuffman((undefined2*)(param_1 + 0x12), PTR_HUF_CODE_INV_1_00134e88, param_2, param_3, (int*)(param_1 + 0x31e0)); iVar4 = 3;
  uVar3 = (uint)*(ushort *)(param_1 + 0x12);
  if (*(ushort *)(param_1 + 0x12) < 0xe) {
    if (uVar3 != 0) {
      if (uVar3 != 1) goto LAB_0012c430;
LAB_0012c454:
      iVar4 = 2;
    }
  }
  else if (uVar3 != 0xf) {
    if (uVar3 == 0xe) goto LAB_0012c454;
LAB_0012c430:
    if (uVar3 - 7 < 2) goto LAB_0012c478;
    iVar4 = 1;
  }
  uVar2 = UnpackBits16(param_2,iVar4,param_3); *(undefined2 *)(param_1 + 0x14) = uVar2;
  *(int *)(param_1 + 0x31e0) = *(int *)(param_1 + 0x31e0) + iVar4;
LAB_0012c478:
  lVar5 = -0x3c;
  do {
    RcBitsToIndex(param_1 + lVar5 + 0x52,param_1 + lVar5 + 0x54,param_2,param_3,param_1 + 0x31e0);
    lVar5 = lVar5 + 4;
  } while (lVar5 != 0);
  if (*(long *)(lVar1 + 0x28) == local_48) {
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

int UnPackResLeft(long param_1,ushort *param_2)

{
  ulong uVar1;
  undefined *puVar2;
  undefined *puVar3;
  undefined8 uVar4;
  undefined8 uVar5;
  int iVar6;
  ushort uVar7;
  ushort uVar8;
  ushort uVar9;
  bool bVar10;
  short sVar11;
  int iVar12;
  short *psVar13;
  ulong uVar14;
  ulong uVar15;
  
  uVar9 = param_2[1];
  iVar6 = *(int *)(param_2 + 0xc);
  puVar2 = PTR_RES_LEFT_ID_120_00134d70;
  if (uVar9 != 0x78) {
    puVar2 = PTR_RES_LEFT_ID_240_00134d68;
  }
  puVar3 = PTR_RES_LEFT_ID_60_00134d78;
  if (uVar9 != 0x3c) {
    puVar3 = puVar2;
  }
  iVar12 = 0;
  if ((0 < iVar6) && (0 < (short)uVar9)) {
    uVar7 = *param_2;
    uVar4 = *(undefined8 *)(param_2 + 4);
    uVar5 = *(undefined8 *)(param_2 + 8);
    uVar14 = 0;
    iVar12 = 0;
    do {
      if ((iVar12 < iVar6) && (0 < (short)uVar7)) {
        uVar8 = *(ushort *)(puVar3 + uVar14 * 2);
        psVar13 = (short *)(param_1 + (ulong)uVar8 * 2);
        uVar15 = 1;
        do {
          sVar11 = UnpackBits16(uVar4,1,uVar5);
          if (0xef < uVar8) {
                    /* WARNING: Subroutine does not return */
            abort();
          }
          if (sVar11 != 1) {
            sVar11 = -1;
          }
          *psVar13 = sVar11;
          uVar1 = uVar15 + 1;
        } while ((iVar12 + (int)uVar15 < iVar6) &&
                (bVar10 = uVar15 < uVar7, psVar13 = psVar13 + 0xf0, uVar15 = uVar1, bVar10));
        iVar12 = iVar12 + (int)uVar1 + -1;
      }
    } while ((iVar12 < iVar6) && (uVar14 = uVar14 + 1, uVar14 < uVar9));
  }
  return iVar12;
}

undefined2 UnpackBits16(undefined8 param_1,undefined4 param_2,undefined8 param_3)
{
  ulong v = 0;
  UnpackBits64(&v, (long)param_1, (uint)param_2, (uint *)(param_3));
  return (undefined2)v;
}

undefined *
UnpackHuffTabIdx(short *param_1,undefined8 param_2,undefined8 param_3,undefined8 param_4)

{
  long lVar1;
  undefined *puVar2;
  short *local_48;
  undefined2 local_40;
  undefined *local_38;
  undefined8 uStack_30;
  long local_28;
  
  lVar1 = tpidr_el0;
  local_28 = *(long *)(lVar1 + 0x28);
  local_38 = PTR_HUF_CODE_INV_1_00134e88;
  local_40 = 0;
  local_48 = param_1;
  uStack_30 = param_2;
  UnpackBitsHuffman((undefined2*)param_1, PTR_HUF_CODE_INV_1_00134e88, param_2, param_3, param_4);
  if ((uint)((long)*param_1 + -1) < 5) {
    if (*(long *)(lVar1 + 0x28) != local_28) {
LAB_0012d010:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    puVar2 = (PTR_HUF_CODE_INV_2_00134a30)[(long)*param_1 + -1];
  }
  else {
    puVar2 = PTR_HUF_CODE_INV_1_00134e88;
    if (*(long *)(lVar1 + 0x28) != local_28) goto LAB_0012d010;
  }
  return puVar2;
}

void L2hcInitFvec(undefined4 param_1,undefined4 *param_2,uint param_3)

{
  ulong uVar1;
  
  if (0 < (int)param_3) {
    uVar1 = (ulong)param_3;
    do {
      uVar1 = uVar1 - 1;
      *param_2 = param_1;
      param_2 = param_2 + 1;
    } while (uVar1 != 0);
  }
  return;
}

void L2hcDecHHB(ulong param_1,long param_2,long param_3)

{
  uint uVar1;
  long lVar2;
  ushort uVar3;
  ushort uVar4;
  ushort uVar5;
  long lVar6;
  undefined4 uVar7;
  short sVar8;
  long lVar9;
  long lVar10;
  ulong uVar11;
  undefined *puVar12;
  ulong uVar13;
  undefined auStack_820 [1920];
  undefined auStack_a0 [16];
  undefined auStack_90 [16];
  long local_80;
  
  lVar6 = tpidr_el0;
  local_80 = *(long *)(lVar6 + 0x28);
  uVar3 = *(ushort *)(param_2 + 4);
  uVar13 = (ulong)uVar3;
  uVar5 = *(ushort *)(param_2 + 0x12);
  uVar4 = *(ushort *)(param_2 + 0x10);
  lVar2 = param_1 + 0x325c;
  L2hcCopyFvec(lVar2,auStack_90,4);
  if ((*(short *)(param_1 + 0x10) == 0) && (*(short *)(param_1 + 0xc) == 0)) {
    L2hcDequantRcHHB(param_1,auStack_90,4);
  }
  uVar1 = (uint)uVar4 + (int)(short)uVar5;
  L2hcRcToA(auStack_90,auStack_a0,4);
  if ((*(short *)(param_1 + 0xc) == 0) &&
     (L2hcDequantExcHHB(param_1,param_2,auStack_820), *(short *)(param_1 + 0xc) == 0)) {
    if (*(short *)(param_1 + 0xe) == 0) {
      if ((short)uVar3 < 1) goto LAB_001300bc;
      uVar11 = 0;
      puVar12 = auStack_820;
      lVar10 = param_3 + (ulong)(ushort)uVar1 * 4;
      do {
        if ((0x3c0 < (uVar1 & 0xffff)) || (1 < uVar11)) goto LAB_001301ec;
        L2hcCopyFvec(puVar12,lVar10,(int)(short)uVar5);
        uVar11 = uVar11 + 1;
        lVar10 = lVar10 + 0xf00;
        puVar12 = puVar12 + 0x3c0;
      } while (uVar13 != uVar11);
    }
    else {
      if ((short)uVar3 < 1) goto LAB_001300bc;
      if (0x3c0 < (uVar1 & 0xffff)) goto LAB_001301ec;
      uVar11 = 0;
      do {
        lVar10 = param_3 + uVar11 * 0xf00 + ((ulong)uVar1 & 0xffff) * 4;
        if (0 < (short)uVar5) {
          sVar8 = 0;
          do {
            lVar9 = (long)sVar8;
            sVar8 = sVar8 + 2;
            *(float *)(lVar10 + lVar9 * 4) = -*(float *)(lVar10 + lVar9 * 4);
          } while (sVar8 < (short)uVar5);
        }
        if (uVar11 == 2) goto LAB_001301ec;
        L2hcDequantApplyGains(lVar10,param_1 + uVar11 * 0x10 + 0x44a8,(ulong)uVar5);
        uVar11 = uVar11 + 1;
      } while (uVar11 != uVar13);
    }
  }
  else {
    uVar7 = DAT_0011003c;
    if ((short)uVar3 < 1) goto LAB_001300bc;
    lVar9 = 0;
    lVar10 = param_3 + (ulong)(ushort)uVar1 * 4;
    do {
      if ((lVar9 == 0x780) ||
         (L2hcInitFvec(uVar7,auStack_820 + lVar9,(int)(short)uVar5), 0x3c0 < (uVar1 & 0xffff)))
      goto LAB_001301ec;
      L2hcInitFvec(uVar7,lVar10,(int)(short)uVar5);
      lVar9 = lVar9 + 0x3c0;
      lVar10 = lVar10 + 0xf00;
    } while (uVar13 * 0x3c0 - lVar9 != 0);
  }
  if (0 < (short)uVar3) {
    if (0x3c0 < (uVar1 & 0xffff)) {
LAB_001301ec:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    lVar9 = param_1 + 0x44c8;
    lVar10 = 0;
    param_3 = param_3 + ((ulong)uVar1 & 0xffff) * 4;
    do {
      if (lVar10 == 0x20) goto LAB_001301ec;
      param_1 = (ulong)uVar5 << 0x10 | param_1 & 0xffffffff00000000 | 4;
      L2hcPolesAzFilter(auStack_a0,param_3,param_3,lVar9 + lVar10,param_1);
      lVar10 = lVar10 + 0x10;
      param_3 = param_3 + 0xf00;
    } while (uVar13 * 0x10 - lVar10 != 0);
  }
LAB_001300bc:
  L2hcCopyFvec(auStack_90,lVar2,4);
  if (*(long *)(lVar6 + 0x28) != local_80) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDecHLB(ulong param_1,long param_2,long param_3)

{
  uint uVar1;
  long lVar2;
  ushort uVar3;
  ushort uVar4;
  ushort uVar5;
  long lVar6;
  undefined4 uVar7;
  short sVar8;
  long lVar9;
  ulong uVar10;
  int iVar11;
  ulong uVar12;
  long lVar13;
  undefined *puVar14;
  ulong uVar15;
  uint uVar16;
  ulong uVar17;
  undefined auStack_820 [1920];
  undefined auStack_a0 [16];
  undefined auStack_90 [16];
  long local_80;
  
  lVar6 = tpidr_el0;
  local_80 = *(long *)(lVar6 + 0x28);
  uVar5 = *(ushort *)(param_2 + 0x12);
  iVar11 = (int)(short)uVar5;
  uVar3 = *(ushort *)(param_2 + 4);
  uVar15 = (ulong)uVar3;
  uVar4 = *(ushort *)(param_2 + 0x10);
  uVar17 = (ulong)uVar4;
  lVar2 = param_1 + 0x324c;
  uVar10 = (ulong)uVar5;
  L2hcCopyFvec(lVar2,auStack_90,4);
  if ((*(short *)(param_1 + 0x10) == 0) && (*(short *)(param_1 + 8) == 0)) {
    L2hcDequantRcHLB(param_1,auStack_90,4);
  }
  L2hcRcToA(auStack_90,auStack_a0,4);
  if ((*(short *)(param_1 + 8) == 0) &&
     (L2hcDequantExcHLB(param_1,param_2,auStack_820), *(short *)(param_1 + 8) == 0)) {
    if (*(short *)(param_1 + 10) == 0) {
      if ((short)uVar3 < 1) goto LAB_0012fdf8;
      uVar12 = 0;
      lVar13 = param_3 + uVar17 * 4;
      puVar14 = auStack_820;
      do {
        if ((0x3c0 < uVar4) || (1 < uVar12)) goto LAB_0012ff14;
        L2hcCopyFvec(puVar14,lVar13,iVar11);
        uVar12 = uVar12 + 1;
        lVar13 = lVar13 + 0xf00;
        puVar14 = puVar14 + 0x3c0;
      } while (uVar15 != uVar12);
    }
    else {
      if ((short)uVar3 < 1) goto LAB_0012fdf8;
      if (0x3c0 < uVar4) goto LAB_0012ff14;
      uVar12 = 0;
      do {
        lVar13 = param_3 + uVar12 * 0xf00 + uVar17 * 4;
        if (0 < (short)uVar5) {
          sVar8 = 0;
          do {
            lVar9 = (long)sVar8;
            sVar8 = sVar8 + 2;
            *(float *)(lVar13 + lVar9 * 4) = -*(float *)(lVar13 + lVar9 * 4);
          } while (sVar8 < (short)uVar5);
        }
        if (uVar12 == 2) goto LAB_0012ff14;
        L2hcDequantApplyGains(lVar13,param_1 + uVar12 * 0x10 + 0x4460,uVar10);
        uVar12 = uVar12 + 1;
      } while (uVar12 != uVar15);
    }
  }
  else {
    uVar7 = DAT_0011003c;
    if ((short)uVar3 < 1) goto LAB_0012fdf8;
    lVar13 = 0;
    lVar9 = param_3 + uVar17 * 4;
    do {
      if ((lVar13 == 0x780) || (L2hcInitFvec(uVar7,auStack_820 + lVar13,iVar11), 0x3c0 < uVar4))
      goto LAB_0012ff14;
      L2hcInitFvec(uVar7,lVar9,iVar11);
      lVar13 = lVar13 + 0x3c0;
      lVar9 = lVar9 + 0xf00;
    } while (uVar15 * 0x3c0 - lVar13 != 0);
  }
  if (0 < (short)uVar3) {
    uVar16 = (uint)uVar4;
    if ((0x3c0 < uVar16) || (uVar1 = uVar16 + (int)(short)uVar5, 0x3c0 < (uVar1 & 0xffff))) {
LAB_0012ff14:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    lVar13 = param_3 + ((ulong)uVar1 & 0xffff) * 4;
    lVar9 = param_3 + uVar17 * 4;
    uVar12 = uVar15;
    do {
      L2hcCopyFvec(lVar9,lVar13,uVar10);
      lVar13 = lVar13 + 0xf00;
      uVar12 = uVar12 - 1;
      lVar9 = lVar9 + 0xf00;
    } while (uVar12 != 0);
    if (0 < (short)uVar3) {
      if (0x3c0 < uVar16) goto LAB_0012ff14;
      lVar13 = 0;
      param_3 = param_3 + uVar17 * 4;
      lVar9 = param_1 + 0x4480;
      do {
        if (lVar13 == 0x20) goto LAB_0012ff14;
        param_1 = uVar10 << 0x10 | param_1 & 0xffffffff00000000 | 4;
        L2hcPolesAzFilter(auStack_a0,param_3,param_3,lVar9 + lVar13,param_1);
        lVar13 = lVar13 + 0x10;
        param_3 = param_3 + 0xf00;
      } while (uVar15 * 0x10 - lVar13 != 0);
    }
  }
LAB_0012fdf8:
  L2hcCopyFvec(auStack_90,lVar2,4);
  if (*(long *)(lVar6 + 0x28) != local_80) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDecLHB(long param_1,int *param_2,long param_3)

{
  int iVar1;
  ushort uVar2;
  ushort uVar3;
  ushort uVar4;
  long lVar5;
  undefined4 uVar6;
  short sVar7;
  long lVar8;
  ulong uVar9;
  int iVar10;
  ulong uVar11;
  long lVar12;
  undefined *puVar13;
  ulong uVar14;
  undefined auStack_840 [1920];
  undefined auStack_c0 [32];
  undefined auStack_a0 [32];
  long local_80;
  
  lVar5 = tpidr_el0;
  local_80 = *(long *)(lVar5 + 0x28);
  uVar4 = *(ushort *)((long)param_2 + 0x12);
  iVar10 = (int)(short)uVar4;
  uVar2 = *(ushort *)(param_2 + 1);
  uVar14 = (ulong)uVar2;
  uVar3 = *(ushort *)(param_2 + 4);
  iVar1 = *param_2;
  uVar9 = (ulong)uVar4;
  if ((*(short *)(param_1 + 0x10) == 0) && (*(short *)(param_1 + 4) == 0)) {
    L2hcDequantRcLHB(param_1,auStack_a0,8); }
  else {
    L2hcCopyFvec(param_1 + 0x322c,auStack_a0,8);
  }
  L2hcRcToA(auStack_a0,auStack_c0,8); if ((*(short *)(param_1 + 4) == 0) &&
     (L2hcDequantExcLHB(param_1,param_2,auStack_840), *(short *)(param_1 + 4) == 0)) {
    if (*(short *)(param_1 + 6) == 0) {
      if ((short)uVar2 < 1) goto LAB_0012fad4;
      uVar11 = 0;
      lVar12 = param_3 + uVar9 * 4;
      puVar13 = auStack_840;
      do {
        if ((0x3c0 < uVar4) || (1 < uVar11)) goto LAB_0012fc14;
        L2hcCopyFvec(puVar13,lVar12,iVar10);
        uVar11 = uVar11 + 1;
        lVar12 = lVar12 + 0xf00;
        puVar13 = puVar13 + 0x3c0;
      } while (uVar14 != uVar11);
    }
    else {
      if ((short)uVar2 < 1) goto LAB_0012fad4;
      if (0x3c0 < uVar4) goto LAB_0012fc14;
      uVar11 = 0;
      do {
        lVar12 = param_3 + uVar11 * 0xf00 + uVar9 * 4;
        if (0 < (short)uVar4) {
          sVar7 = 0;
          do {
            lVar8 = (long)sVar7;
            sVar7 = sVar7 + 2;
            *(float *)(lVar12 + lVar8 * 4) = -*(float *)(lVar12 + lVar8 * 4);
          } while (sVar7 < (short)uVar4);
        }
        if (uVar11 == 2) goto LAB_0012fc14;
        L2hcDequantApplyGains(lVar12,param_1 + uVar11 * 0x10 + 0x4438,uVar9);
        uVar11 = uVar11 + 1;
      } while (uVar11 != uVar14);
    }
  }
  else {
    uVar6 = DAT_0011003c;
    if ((short)uVar2 < 1) goto LAB_0012fad4;
    lVar12 = 0;
    lVar8 = param_3 + uVar9 * 4;
    do {
      if ((lVar12 == 0x780) || (L2hcInitFvec(uVar6,auStack_840 + lVar12,iVar10), 0x3c0 < uVar4))
      goto LAB_0012fc14;
      L2hcInitFvec(uVar6,lVar8,iVar10);
      lVar12 = lVar12 + 0x3c0;
      lVar8 = lVar8 + 0xf00;
    } while (uVar14 * 0x3c0 - lVar12 != 0);
  }
  if ((0x15887 < iVar1) && (0 < (short)uVar2)) {
    if ((0x3c0 < uVar4) || (0x3c0 < uVar3)) goto LAB_0012fc14;
    lVar8 = param_3 + uVar9 * 4;
    lVar12 = param_3 + (ulong)uVar3 * 4;
    uVar11 = uVar14;
    do {
      L2hcCopyFvec(lVar8,lVar12,uVar9);
      lVar12 = lVar12 + 0xf00;
      uVar11 = uVar11 - 1;
      lVar8 = lVar8 + 0xf00;
    } while (uVar11 != 0);
  }
  if (0 < (short)uVar2) {
    if (0x3c0 < uVar4) {
LAB_0012fc14:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    lVar12 = 0;
    param_3 = param_3 + uVar9 * 4;
    do {
      if (lVar12 == 0x80) goto LAB_0012fc14;
      L2hcPolesAzFilter(auStack_c0,param_3,param_3,param_1 + 0x43b8 + lVar12,uVar9 << 0x10 | 8);
      lVar12 = lVar12 + 0x40;
      param_3 = param_3 + 0xf00;
    } while (uVar14 * 0x40 - lVar12 != 0);
  }
LAB_0012fad4:
  L2hcCopyFvec(auStack_a0,param_1 + 0x322c,8);
  if (*(long *)(lVar5 + 0x28) != local_80) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDecLLB(long param_1,long param_2,long param_3)

{
  ushort uVar1;
  ushort uVar2;
  long lVar3;
  double dVar4;
  code *pcVar5;
  ulong uVar6;
  float *pfVar7;
  ulong uVar8;
  ulong uVar9;
  long lVar10;
  ulong uVar11;
  float *pfVar12;
  ulong uVar13;
  float fVar14;
  float local_880 [480];
  undefined auStack_100 [64];
  float local_c0 [16];
  long local_80;
  
  lVar3 = tpidr_el0;
  local_80 = *(long *)(lVar3 + 0x28);
  uVar1 = *(ushort *)(param_2 + 4);
  uVar2 = *(ushort *)(param_2 + 0x12);
  uVar9 = (ulong)uVar2;
  L2hcFastDecLTP(param_1,uVar9,uVar1); if (*(short *)(param_1 + 0x10) == 0) {
    L2hcDequantRcLLB(param_1,local_c0,0x10); }
  else {
    L2hcCopyFvec(param_1 + 0x31ec,local_c0,0x10);
  }
  L2hcRcToA(local_c0,auStack_100,0x10); L2hcDequantExcLLB(param_1,param_2,local_880); dVar4 = DAT_0010fe20;
  if ((short)uVar1 < 1) {
    L2hcCopyFvec(local_c0,param_1 + 0x31ec,0x10);
  }
  else {
    uVar13 = 0;
    uVar11 = 0;
    pfVar12 = (float *)(param_1 + 0x3788);
    do {
      if (uVar11 == 2) goto LAB_0012f8ec;
      uVar6 = uVar9;
      pfVar7 = pfVar12;
      uVar8 = uVar13;
      if (0 < (short)uVar2) {
        do {
          if (0x77f < uVar8) {
                    /* WARNING: Does not return */
            pcVar5 = (code *)SoftwareBreakpoint(1,0x12f8ec);
            (*pcVar5)();
          }
          uVar6 = uVar6 - 1;
          *pfVar7 = *(float *)((long)local_880 + uVar8) + *pfVar7;
          pfVar7 = pfVar7 + 1;
          uVar8 = uVar8 + 4;
        } while (uVar6 != 0);
      }
      pfVar7 = local_880 + uVar11 * 0xf0;
      if (*(short *)(param_1 + 0x94) == 0) {
        fVar14 = 0.0;
      }
      else {
        fVar14 = (float)((double)local_c0[0] * -0.25 + dVar4);
      }
      *(float *)(param_1 + 0x3278) = fVar14;
      L2hcPreemphasizeFilter
                (fVar14,(float*)(param_1 + uVar11 * 0x844 + 0x3788),pfVar7,(float*)(param_1 + uVar11 * 4 + 0x32fc),uVar9);
      if (0x3c0 < uVar2) goto LAB_0012f8ec;
      lVar10 = param_3 + uVar11 * 0xf00;
      L2hcCopyFvec(pfVar7,lVar10 + uVar9 * 4,uVar9);
      L2hcPolesAzFilter(auStack_100,pfVar7,lVar10,param_1 + uVar11 * 0x40 + 0x327c,
                        uVar9 << 0x10 | 0x10); 
      uVar11 = uVar11 + 1;
      uVar13 = uVar13 + 0x3c0;
      pfVar12 = pfVar12 + 0x211;
    } while (uVar11 != uVar1);
    L2hcCopyFvec(local_c0,param_1 + 0x31ec,0x10);
    if (0 < (short)uVar1) {
      uVar11 = 0;
      param_1 = param_1 + 0x3304;
      do {
        if ((uVar11 == 2) || (0x211 < uVar2)) {
LAB_0012f8ec:
                    /* WARNING: Subroutine does not return */
          abort();
        }
        L2hcCopyFvec(param_1 + uVar9 * 4,param_1,0x121);
        uVar11 = uVar11 + 1;
        param_1 = param_1 + 0x844;
      } while (uVar1 != uVar11);
    }
  }
  if (*(long *)(lVar3 + 0x28) != local_80) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDeemphasizeFilter(float param_1,float *param_2,float *param_3,float *param_4,short param_5)

{
  uint uVar1;
  ulong uVar2;
  float *pfVar3;
  float fVar4;
  
  fVar4 = -param_1;
  if (0.0 <= param_1) {
    fVar4 = param_1;
  }
  uVar1 = (uint)param_5;
  uVar2 = (ulong)uVar1;
  if (DAT_0010fe80 <= (double)fVar4) {
    if (0 < (int)uVar1) {
      fVar4 = *param_4;
      do {
        uVar2 = uVar2 - 1;
        fVar4 = *param_2 + fVar4 * param_1;
        *param_3 = fVar4;
        *param_4 = fVar4;
        param_2 = param_2 + 1;
        param_3 = param_3 + 1;
      } while (uVar2 != 0);
    }
  }
  else {
    pfVar3 = param_3;
    if (0 < (int)uVar1) {
      do {
        uVar2 = uVar2 - 1;
        *pfVar3 = *param_2;
        param_2 = param_2 + 1;
        pfVar3 = pfVar3 + 1;
      } while (uVar2 != 0);
    }
    *param_4 = param_3[(int)(uVar1 - 1)];
  }
  return;
}

void L2hcPreemphasizeFilter
               (float param_1,float *param_2,float *param_3,float *param_4,undefined4 param_5)

{
  uint uVar1;
  bool bVar2;
  float *pfVar3;
  float *pfVar4;
  long lVar5;
  float fVar6;
  float fVar7;
  
  fVar6 = *param_2;
  uVar1 = (uint)(short)param_5;
  *param_3 = fVar6 - *param_4 * param_1;
  fVar7 = -param_1;
  if (0.0 <= param_1) {
    fVar7 = param_1;
  }
  bVar2 = DAT_0010fe80 <= (double)fVar7;
  *param_4 = param_2[(int)(uVar1 - 1)];
  if (bVar2) {
    if (1 < (int)uVar1) {
      lVar5 = (ulong)uVar1 - 1;
      pfVar3 = param_3 + 1;
      pfVar4 = param_2 + 1;
      do {
        fVar7 = *pfVar4;
        lVar5 = lVar5 + -1;
        *pfVar3 = fVar7 - fVar6 * param_1;
        pfVar3 = pfVar3 + 1;
        pfVar4 = pfVar4 + 1;
        fVar6 = fVar7;
      } while (lVar5 != 0);
    }
  }
  else if (param_2 != param_3) {
    L2hcCopyFvec(param_2,param_3,param_5);
    return;
  }
  return;
}

void L2hcQmfSynthesis(long param_1,long param_2,ulong param_3,long param_4,long param_5)

{
  float *pfVar1;
  long lVar2;
  undefined *puVar3;
  undefined *puVar4;
  code *pcVar5;
  ulong uVar6;
  float *pfVar7;
  long lVar8;
  float fVar9;
  float fVar10;
  float local_f68 [480];
  float local_7e8 [480];
  long local_68;
  
  puVar4 = PTR_QMF_ALL_PASS_A1_00134ca8;
  puVar3 = PTR_QMF_ALL_PASS_A0_00134ca0;
  lVar2 = tpidr_el0;
  local_68 = *(long *)(lVar2 + 0x28);
  if (0 < (short)param_3) {
    uVar6 = 0;
    do {
      if (uVar6 == 0x1e0) goto LAB_00115134;
      if ((uVar6 & 0x3fffffffffffffff) == 0x1e0) goto LAB_00115130;
      fVar9 = *(float *)(param_1 + uVar6 * 4);
      fVar10 = *(float *)(param_2 + uVar6 * 4);
      local_f68[uVar6] = fVar9 + fVar10;
      if (uVar6 == 0x1e0) goto LAB_00115130;
      local_7e8[uVar6] = fVar9 - fVar10;
      uVar6 = uVar6 + 1;
    } while ((param_3 & 0xffff) != uVar6);
  }
  lVar8 = 0;
  
  do {
    L2hcQmfAllpass(*(float *)(puVar4 + lVar8),local_f68,param_3 & 0xffffffff,local_f68,param_5)
    ;
    
    L2hcQmfAllpass(*(float *)(puVar3 + lVar8),local_7e8,param_3 & 0xffffffff,local_7e8,
                   param_5 + 0x18);
    lVar8 = lVar8 + 4;
    param_5 = param_5 + 8;
  } while (lVar8 != 0xc);
  if (0 < (short)param_3) {
    uVar6 = 0;
    pfVar7 = (float *)(param_4 + 4);
    do {
      if (uVar6 == 0x1e0) {
LAB_00115134:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      if (((uVar6 & 0x3fffffffffffffff) == 0x1e0) || (*pfVar7 = local_f68[uVar6], uVar6 == 0x1e0)) {
LAB_00115130:
                    /* WARNING: Does not return */
        pcVar5 = (code *)SoftwareBreakpoint(1,0x115134);
        (*pcVar5)();
      }
      pfVar1 = local_7e8 + uVar6;
      uVar6 = uVar6 + 1;
      pfVar7[-1] = *pfVar1;
      pfVar7 = pfVar7 + 2;
    } while ((param_3 & 0xffff) != uVar6);
  }
  if (*(long *)(lVar2 + 0x28) == local_68) {
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void L2hcCopyFvec(long param_1,long param_2,short param_3)

{
  short sVar1;
  long lVar2;
  undefined4 *puVar3;
  undefined4 *puVar4;
  undefined4 uVar5;
  undefined4 uVar6;
  undefined4 uVar7;
  undefined4 uVar8;
  undefined4 uVar9;
  undefined4 uVar10;
  undefined4 uVar11;
  undefined4 uVar12;
  undefined4 uVar13;
  undefined4 uVar14;
  undefined4 uVar15;
  undefined4 uVar16;
  undefined4 uVar17;
  undefined4 uVar18;
  undefined4 uVar19;
  
  if (param_3 < 0x10) {
    sVar1 = 0;
  }
  else {
    sVar1 = 0;
    do {
      puVar3 = (undefined4 *)(param_1 + (long)sVar1 * 4);
      uVar8 = puVar3[1];
      uVar12 = puVar3[2];
      uVar16 = puVar3[3];
      uVar5 = puVar3[4];
      uVar9 = puVar3[5];
      uVar13 = puVar3[6];
      uVar17 = puVar3[7];
      uVar6 = puVar3[8];
      uVar10 = puVar3[9];
      uVar14 = puVar3[10];
      uVar18 = puVar3[0xb];
      uVar7 = puVar3[0xc];
      uVar11 = puVar3[0xd];
      uVar15 = puVar3[0xe];
      uVar19 = puVar3[0xf];
      puVar4 = (undefined4 *)(param_2 + (long)sVar1 * 4);
      sVar1 = sVar1 + 0x10;
      *puVar4 = *puVar3;
      puVar4[1] = uVar8;
      puVar4[2] = uVar12;
      puVar4[3] = uVar16;
      puVar4[4] = uVar5;
      puVar4[5] = uVar9;
      puVar4[6] = uVar13;
      puVar4[7] = uVar17;
      puVar4[8] = uVar6;
      puVar4[9] = uVar10;
      puVar4[10] = uVar14;
      puVar4[0xb] = uVar18;
      puVar4[0xc] = uVar7;
      puVar4[0xd] = uVar11;
      puVar4[0xe] = uVar15;
      puVar4[0xf] = uVar19;
    } while ((int)sVar1 < param_3 + -0xf);
  }
  if (sVar1 < param_3) {
    lVar2 = (long)param_3 - (long)sVar1;
    puVar3 = (undefined4 *)(param_1 + (long)sVar1 * 4);
    puVar4 = (undefined4 *)(param_2 + (long)sVar1 * 4);
    do {
      lVar2 = lVar2 + -1;
      *puVar4 = *puVar3;
      puVar3 = puVar3 + 1;
      puVar4 = puVar4 + 1;
    } while (lVar2 != 0);
  }
  return;
}

void FUN_0012b338(long param_1,short param_2,ushort param_3)

{
  uint uVar1;
  short sVar2;
  long lVar3;
  code *pcVar4;
  ulong uVar5;
  long lVar6;
  int iVar7;
  ulong uVar9;
  ulong uVar10;
  float local_f58 [960];
  long local_58;
  int iVar8;
  
  lVar3 = tpidr_el0;
  local_58 = *(long *)(lVar3 + 0x28);
  uVar10 = (ulong)param_3;
  sVar2 = *(short *)(param_1 + 0x20);
  uVar9 = (ulong)sVar2;
  iVar7 = (int)sVar2;
  iVar8 = (int)sVar2;
  if (param_2 == 1) {
    uVar1 = iVar8 >> 1;
    UnfoldMDCT(param_1 + uVar10 * 0xf00 + (long)(int)uVar1 * 4 + 0xe50c,
               *(undefined8 *)(param_1 + 0xf8),uVar9 & 0xffffffff,1,local_f58);
    if ((int)uVar1 < iVar8) {
      lVar6 = 0;
      do {
        if ((1 < param_3) || (0x77f < (ulong)uVar1 + lVar6)) goto LAB_0012b5e0;
        *(undefined4 *)(uVar10 * 0x1e00 + (ulong)uVar1 * 4 + param_1 + 0xa3a4 + lVar6 * 4) =
             *(undefined4 *)(param_1 + uVar10 * 0xf00 + 0xe50c + lVar6 * 4);
        lVar6 = lVar6 + 1;
      } while ((int)(uVar1 + (int)lVar6) < iVar7);
    }
    if (iVar7 < iVar7 * 2) {
      uVar5 = 0;
      do {
        if (((0x3bf < uVar5) || (1 < param_3)) || (0x77f < uVar9 + uVar5)) goto LAB_0012b5e0;
        if (uVar5 == 0x3c0) goto LAB_0012b5e4;
        *(float *)(uVar10 * 0x1e00 + (uVar9 & 0xffffffff) * 4 + param_1 + 0xa3a4 + uVar5 * 4) =
             local_f58[uVar5];
        uVar5 = uVar5 + 1;
      } while (iVar7 + (int)uVar5 < iVar7 * 2);
    }
  }
  else if (param_2 == 0) {
    lVar6 = param_1 + uVar10 * 0xf00 + 0xe50c;
    L2HCDelayCompensateLEFT
              ((0x15887 < *(int *)(param_1 + 0x18)) ? DAT_0010fcbc : DAT_0010fcb8,
               lVar6,(uint)(iVar7 + *(short *)(param_1 + 0x100) * -2) >> 1,uVar9 & 0xffffffff);
    UnfoldMDCT(lVar6,*(undefined8 *)(param_1 + 0xf8),uVar9 & 0xffffffff,0,local_f58);
    if (0 < iVar8) {
      if (1 < param_3) {
LAB_0012b5e0:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      uVar5 = 0;
      lVar6 = param_1 + uVar10 * 0x1e00 + 0xa3a4;
      do {
        if (uVar5 == 0x3c0) goto LAB_0012b5e0;
        if ((uVar5 & 0x3fffffffffffffff) == 0x3c0) {
LAB_0012b5e4:
                    /* WARNING: Does not return */
          pcVar4 = (code *)SoftwareBreakpoint(1,0x12b5e8);
          (*pcVar4)();
        }
        *(float *)(lVar6 + uVar5 * 4) = *(float *)(lVar6 + uVar5 * 4) + local_f58[uVar5];
        uVar5 = uVar5 + 1;
      } while (uVar9 != uVar5);
      if (1 < iVar8) {
        lVar6 = 0;
        do {
          if ((1 < param_3) || (0x77f < uVar9 + lVar6)) goto LAB_0012b5e0;
          *(undefined4 *)(uVar10 * 0x1e00 + (uVar9 & 0xffffffff) * 4 + param_1 + 0xa3a4 + lVar6 * 4)
               = *(undefined4 *)
                  (uVar10 * 0xf00 + (long)iVar7 * 4 + (long)(iVar7 >> 1) * -4 + param_1 + 0xe50c +
                  lVar6 * 4);
          lVar6 = lVar6 + 1;
        } while (iVar7 + (int)lVar6 < iVar7 + (iVar7 >> 1));
      }
    }
  }
  if (*(long *)(lVar3 + 0x28) != local_58) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

undefined8 UnpackBits64(ulong *param_1,long param_2,uint param_3,uint *param_4)

{
  ulong *puVar1;
  ulong *puVar2;
  uint uVar3;
  ulong uVar4;
  
  uVar3 = *param_4;
  puVar1 = (ulong *)(param_2 + 0x560);
  if ((int)param_4[1] < 0xad) {
    puVar1 = (ulong *)(param_2 + (long)(int)param_4[1] * 8);
  }
  if ((int)uVar3 < (int)param_3) {
    if (0x40 < uVar3) {
LAB_00113948:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    puVar2 = (ulong *)(param_2 + 0x560);
    if ((long)(puVar1 + 1) - param_2 < 0x561) {
      puVar2 = puVar1 + 1;
    }
    *param_1 = (*(ulong *)(PTR_BIT_MASK_00134c98 + (ulong)uVar3 * 8) & *puVar1) <<
               ((ulong)(param_3 - uVar3) & 0x3f);
    uVar3 = *param_4;
    *param_4 = (uVar3 - param_3) + 0x40;
    param_4[1] = param_4[1] + 1;
    uVar4 = *param_1 | *puVar2 >> ((ulong)(uVar3 - param_3) & 0x3f);
  }
  else {
    *param_4 = uVar3 - param_3;
    if (0x40 < param_3) goto LAB_00113948;
    uVar4 = *puVar1 >> ((ulong)(uVar3 - param_3) & 0x3f) &
            *(ulong *)(PTR_BIT_MASK_00134c98 + (ulong)param_3 * 8);
  }
  *param_1 = uVar4;
  return 0;
}

void UnpackBitsHuffman(undefined2 *out, undefined *tab, undefined8 lvec, int *reader, int *bits)
{
  ulong local_50 = *(ulong *)reader;
  uint uVar8 = UnpackBits16(lvec, 0x10, &local_50);
  short sVar4;
  *out = (short)uVar8;
  short sVar9;
  if ((uVar8 & 0xffff) == 0) {
    sVar9 = 0x11;
  } else {
    ushort uVar7 = 0;
    ushort uVar10;
    do {
      uVar10 = uVar7;
      if (0xe < uVar10) break;
      uVar8 = uVar8 >> 1 & 0x7fff;
      uVar7 = uVar10 + 1;
    } while (uVar8 != 0);
    sVar9 = 0x10 - uVar10;
  }
  sVar4 = 0;
  long lVar2 = (long)sVar4;
  if (sVar4 < 0 || sVar9 <= sVar4) { lVar2 = (long)sVar9 + -1; }
  if (sVar4 < 0 || sVar9 <= sVar4) { sVar4 = sVar9; }
  *out = *(undefined2 *)(tab + lVar2 * 2);
  *bits = *bits + (int)sVar4;
  int iVar5 = *reader - (int)sVar4;
  uint uVar1 = iVar5 + 0x40;
  uint uVar2 = iVar5 + 0x7f;
  if (-1 < (int)uVar1) { uVar2 = uVar1; }
  *reader = uVar1 - (uVar2 & 0xffffffc0);
  reader[1] = reader[1] - (iVar5 >> 0x1f);
  (void)lvec;
}

void RcBitsToIndex(short *param_1,undefined2 *param_2,undefined8 param_3,undefined8 param_4,
                  int *param_5)

{
  int iVar1;
  long lVar2;
  undefined2 uVar3;
  int iVar4;
  short *local_68;
  undefined2 local_60;
  undefined *local_58;
  undefined8 uStack_50;
  long local_48;
  
  lVar2 = tpidr_el0;
  local_48 = *(long *)(lVar2 + 0x28);
  local_58 = PTR_HUF_CODE_INV_1_00134e88;
  local_60 = 0;
  local_68 = param_1;
  uStack_50 = param_3;
  UnpackBitsHuffman(param_2, PTR_HUF_CODE_INV_1_00134e88, param_3, param_4, param_5);
  iVar4 = 2;
  if (1 < *param_1) {
    iVar4 = 3;
  }
  iVar1 = 4;
  if (*param_1 < 4) {
    iVar1 = iVar4;
  }
  uVar3 = UnpackBits16(param_3,iVar1,param_4);
  *param_2 = uVar3;
  *param_5 = *param_5 + iVar1;
  if (*(long *)(lVar2 + 0x28) == local_48) {
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void L2hcDequantApplyGains(long param_1,long param_2,ushort param_3)

{
  double dVar1;
  double dVar2;
  float fVar3;
  long lVar4;
  ulong uVar5;
  short sVar6;
  float fVar7;
  double dVar8;
  float fVar9;
  
  fVar3 = DAT_00110054;
  dVar2 = DAT_0010fd18;
  dVar1 = DAT_0010fce0;
  if (0x3b < (short)param_3) {
    uVar5 = 0;
    sVar6 = 0;
    do {
      lVar4 = param_1 + ((long)(uVar5 * 0x3c000000000000) >> 0x2e);
      fVar7 = (float)L2hcCorrFvec(lVar4,lVar4,0x3c);
      if ((short)((short)uVar5 * 0x3c) < 0x7fc4) {
        fVar9 = *(float *)(param_2 + uVar5 * 4);
        dVar8 = (double)SQRT(fVar7 * fVar3);
        if ((double)SQRT(fVar7 * fVar3) <= dVar2) {
          dVar8 = dVar2;
        }
        lVar4 = (long)sVar6;
        do {
          *(float *)(param_1 + lVar4 * 4) =
               *(float *)(param_1 + lVar4 * 4) * (float)(((double)fVar9 * dVar1) / dVar8);
          lVar4 = lVar4 + 1;
        } while (lVar4 < (long)(uVar5 * 0x3c000000000000 + 0x3c000000000000) >> 0x30);
      }
      uVar5 = uVar5 + 1;
      sVar6 = sVar6 + 0x3c;
    } while (uVar5 != (ulong)param_3 / 0x3c);
  }
  return;
}

void L2hcDequantExcHHB(long param_1,long param_2,undefined8 param_3)

{
  short sVar1;
  long lVar2;
  short sVar3;
  long lVar4;
  short *psVar5;
  float *pfVar6;
  ulong uVar7;
  float *pfVar8;
  short *psVar9;
  double dVar10;
  long local_d0;
  long lStack_c8;
  long local_c0;
  long lStack_b8;
  long local_b0;
  undefined2 local_a8;
  long local_98;
  
  lVar2 = tpidr_el0;
  local_98 = *(long *)(lVar2 + 0x28);
  if (*(short *)(param_1 + 0xe) == 0) {
    local_d0 = param_1 + 0x2686;
    lStack_c8 = param_1 + 0x2682;
    local_a8 = 3;
    local_c0 = param_1 + 0x269e;
    lStack_b8 = param_1 + 0x2a5e;
    local_b0 = param_1 + 0x2e1e;
    unsigned char ec[0x30];
    mk_exc(ec,(void*)local_d0,(void*)lStack_c8,(void*)local_c0,(void*)lStack_b8,(void*)local_b0,local_a8);
    L2hcDequantExc(param_1,param_2,param_3,param_1 + 0x44a8,ec);
  }
  else {
    sVar3 = *(short *)(param_2 + 4);
    if (0 < sVar3) {
      sVar1 = *(short *)(param_2 + 0x12);
      psVar5 = (short *)(param_1 + 0x2686);
      lVar4 = 0;
      pfVar6 = (float *)(param_1 + 0x44a8);
      do {
        if (lVar4 == 2) {
                    /* WARNING: Subroutine does not return */
          abort();
        }
        uVar7 = (ulong)((uint)((ulong)((long)(int)sVar1 * 0x88888889) >> 0x25) -
                       ((int)sVar1 >> 0x1f)) & 0xffff;
        pfVar8 = pfVar6;
        psVar9 = psVar5;
        if (0x3b < sVar1) {
          do {
            dVar10 = l2hc_legacy_pow10((int)*psVar9);
            uVar7 = uVar7 - 1;
            *pfVar8 = (float)(dVar10 + -1.0);
            pfVar8 = pfVar8 + 1;
            psVar9 = psVar9 + 1;
          } while (uVar7 != 0);
          sVar3 = *(short *)(param_2 + 4);
        }
        lVar4 = lVar4 + 1;
        psVar5 = psVar5 + 4;
        pfVar6 = pfVar6 + 4;
      } while (lVar4 < sVar3);
    }
  }
  if (*(long *)(lVar2 + 0x28) != local_98) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDequantRcHHB(long param_1,long param_2,ushort param_3)

{
  long lVar1;
  
  if (0 < (short)param_3) {
    lVar1 = 0;
    do {
      if (lVar1 == 0x10) {
                    /* WARNING: Subroutine does not return */
        abort();
      }
      L2hcQequantOneRc(param_2 + lVar1,*(undefined2 *)(param_1 + lVar1 + 0x82),
                       *(undefined2 *)(param_1 + lVar1 + 0x84));
      lVar1 = lVar1 + 4;
    } while ((ulong)param_3 * 4 - lVar1 != 0);
  }
  return;
}

void L2hcPolesAzFilter(float *param_1,long param_2,long param_3,float *param_4,ulong param_5)

{
  uint uVar1;
  int iVar2;
  int iVar3;
  ulong uVar4;
  long lVar5;
  float *pfVar6;
  float *pfVar7;
  float *pfVar8;
  float fVar9;
  
  iVar2 = (int)param_5;
  if (0xffff < iVar2) {
    uVar1 = iVar2 >> 0x10;
    lVar5 = (-(param_5 >> 0xf & 1) & 0xfffffffffffc0000 | (param_5 & 0xffff) << 2) - 4;
    uVar4 = 0;
    if ((int)uVar1 < 2) {
      uVar1 = 1;
    }
    do {
      fVar9 = *(float *)(param_2 + uVar4 * 4);
      pfVar6 = (float *)((long)param_1 + lVar5);
      pfVar7 = (float *)((long)param_4 + lVar5);
      pfVar8 = param_4 + ((int)(short)param_5 - 2);
      iVar3 = (short)param_5 + 1;
      if (0x10000 < iVar2 * 0x10000) {
        do {
          iVar3 = iVar3 + -1;
          fVar9 = fVar9 - *pfVar6 * *pfVar7;
          *pfVar7 = *pfVar8;
          pfVar6 = pfVar6 + -1;
          pfVar7 = pfVar7 + -1;
          pfVar8 = pfVar8 + -1;
        } while (2 < iVar3);
      }
      fVar9 = fVar9 - *param_1 * *param_4;
      *param_4 = fVar9;
      *(float *)(param_3 + uVar4 * 4) = fVar9;
      uVar4 = uVar4 + 1;
    } while (uVar4 != uVar1);
  }
  return;
}

void L2hcRcToA(long param_1,long param_2,short param_3)

{
  uint uVar1;
  long lVar2;
  code *pcVar3;
  undefined8 uVar4;
  ulong uVar5;
  long lVar6;
  ulong uVar7;
  ulong uVar8;
  float fVar9;
  float fVar10;
  float local_9c [17];
  long local_58;
  
  lVar2 = tpidr_el0;
  uVar1 = (uint)param_3;
  local_58 = *(long *)(lVar2 + 0x28);
  if (0 < (int)uVar1) {
    fVar10 = 1.0;
    uVar8 = 0;
    do {
      fVar9 = *(float *)(param_1 + uVar8 * 4);
      fVar10 = fVar10 * (1.0 - fVar9 * fVar9);
      if (fVar10 <= 0.0) {
        L2hcInitFvec(0,param_2,(ulong)uVar1);
        L2hcInitFvec(0,param_1,uVar1);
        uVar4 = 1;
        goto LAB_00115e78;
      }
      if (uVar8 != 0) {
        uVar5 = 0;
        lVar6 = -1;
        do {
          if ((lVar6 == -0x12) || (0x10 < (uint)(uVar8 + lVar6))) {
                    /* WARNING: Subroutine does not return */
            abort();
          }
          if (((uVar5 & 0x3fffffffffffffff) == 0x11) ||
             (uVar7 = uVar8 + lVar6 & 0xffffffff, 0x10 < uVar7)) {
                    /* WARNING: Does not return */
            pcVar3 = (code *)SoftwareBreakpoint(1,0x115eac);
            (*pcVar3)();
          }
          lVar6 = lVar6 + -1;
          *(float *)(param_2 + uVar5 * 4) =
               local_9c[uVar5] + *(float *)(param_1 + uVar8 * 4) * local_9c[uVar7];
          uVar5 = uVar5 + 1;
        } while (uVar8 != uVar5);
        fVar9 = *(float *)(param_1 + uVar8 * 4);
      }
      *(float *)(param_2 + uVar8 * 4) = fVar9;
      uVar8 = uVar8 + 1;
      L2hcCopyFvec(param_2,local_9c,uVar8 & 0xffffffff);
    } while (uVar8 != uVar1);
  }
  uVar4 = 0;
LAB_00115e78:
  if (*(long *)(lVar2 + 0x28) != local_58) {
                    /* WARNING: Subroutine does not return */
    __stack_chk_fail();
  }
  return;
}

void L2hcDequantExcHLB(long param_1,long param_2,undefined8 param_3)

{
  short sVar1;
  long lVar2;
  short sVar3;
  long lVar4;
  short *psVar5;
  float *pfVar6;
  ulong uVar7;
  float *pfVar8;
  short *psVar9;
  double dVar10;
  long local_d0;
  long lStack_c8;
  long local_c0;
  long lStack_b8;
  long local_b0;
  undefined2 local_a8;
  long local_98;
  
  lVar2 = tpidr_el0;
  local_98 = *(long *)(lVar2 + 0x28);
  if (*(short *)(param_1 + 10) == 0) {
    local_d0 = param_1 + 0x1b2a;
    lStack_c8 = param_1 + 0x1b26;
    local_a8 = 2;
    local_c0 = param_1 + 0x1b42;
    lStack_b8 = param_1 + 0x1f02;
    local_b0 = param_1 + 0x22c2;
    unsigned char ec[0x30];
    mk_exc(ec,(void*)local_d0,(void*)lStack_c8,(void*)local_c0,(void*)lStack_b8,(void*)local_b0,local_a8);
    L2hcDequantExc(param_1,param_2,param_3,param_1 + 0x4460,ec);
  }
  else {
    sVar3 = *(short *)(param_2 + 4);
    if (0 < sVar3) {
      sVar1 = *(short *)(param_2 + 0x12);
      psVar5 = (short *)(param_1 + 0x1b2a);
      lVar4 = 0;
      pfVar6 = (float *)(param_1 + 0x4460);
      do {
        if (lVar4 == 2) {
                    /* WARNING: Subroutine does not return */
          abort();
        }
        uVar7 = (ulong)((uint)((ulong)((long)(int)sVar1 * 0x88888889) >> 0x25) -
                       ((int)sVar1 >> 0x1f)) & 0xffff;
        pfVar8 = pfVar6;
        psVar9 = psVar5;
        if (0x3b < sVar1) {
          do {
            dVar10 = l2hc_legacy_pow10((int)*psVar9);
            uVar7 = uVar7 - 1;
            *pfVar8 = (float)(dVar10 + -1.0);
            pfVar8 = pfVar8 + 1;
            psVar9 = psVar9 + 1;
          } while (uVar7 != 0);
          sVar3 = *(short *)(param_2 + 4);
        }
        lVar4 = lVar4 + 1;
        psVar5 = psVar5 + 4;
        pfVar6 = pfVar6 + 4;
      } while (lVar4 < sVar3);
    }
  }
  if (*(long *)(lVar2 + 0x28) != local_98) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDequantRcHLB(long param_1,long param_2,ushort param_3)

{
  long lVar1;
  
  if (0 < (short)param_3) {
    lVar1 = 0;
    do {
      if (lVar1 == 0x10) {
                    /* WARNING: Subroutine does not return */
        abort();
      }
      L2hcQequantOneRc(param_2 + lVar1,*(undefined2 *)(param_1 + lVar1 + 0x72),
                       *(undefined2 *)(param_1 + lVar1 + 0x74));
      lVar1 = lVar1 + 4;
    } while ((ulong)param_3 * 4 - lVar1 != 0);
  }
  return;
}

void L2hcDequantExcLHB(long param_1,long param_2,undefined8 param_3)

{
  short sVar1;
  long lVar2;
  short sVar3;
  long lVar4;
  float *pfVar5;
  short *psVar6;
  ulong uVar7;
  float *pfVar8;
  short *psVar9;
  double dVar10;
  long local_d0;
  long lStack_c8;
  long local_c0;
  long lStack_b8;
  long local_b0;
  undefined2 local_a8;
  long local_98;
  
  lVar2 = tpidr_el0;
  local_98 = *(long *)(lVar2 + 0x28);
  if (*(short *)(param_1 + 6) == 0) {
    local_d0 = param_1 + 0xfce;
    lStack_c8 = param_1 + 0xfca;
    local_c0 = param_1 + 0xfe6;
    lStack_b8 = param_1 + 0x13a6;
    local_b0 = param_1 + 0x1766;
    local_a8 = 1;
    unsigned char ec[0x30];
    mk_exc(ec,(void*)local_d0,(void*)lStack_c8,(void*)local_c0,(void*)lStack_b8,(void*)local_b0,local_a8);
    L2hcDequantExc(param_1,param_2,param_3,param_1 + 0x4438,ec);
  }
  else {
    sVar3 = *(short *)(param_2 + 4);
    if (0 < sVar3) {
      sVar1 = *(short *)(param_2 + 0x12);
      lVar4 = 0;
      pfVar5 = (float *)(param_1 + 0x4438);
      psVar6 = (short *)(param_1 + 0xfce);
      do {
        if (lVar4 == 2) {
                    /* WARNING: Subroutine does not return */
          abort();
        }
        uVar7 = (ulong)((uint)((ulong)((long)(int)sVar1 * 0x88888889) >> 0x25) -
                       ((int)sVar1 >> 0x1f)) & 0xffff;
        pfVar8 = pfVar5;
        psVar9 = psVar6;
        if (0x3b < sVar1) {
          do {
            dVar10 = l2hc_legacy_pow10((int)*psVar9);
            uVar7 = uVar7 - 1;
            *pfVar8 = (float)(dVar10 + -1.0);
            pfVar8 = pfVar8 + 1;
            psVar9 = psVar9 + 1;
          } while (uVar7 != 0);
          sVar3 = *(short *)(param_2 + 4);
        }
        lVar4 = lVar4 + 1;
        psVar6 = psVar6 + 4;
        pfVar5 = pfVar5 + 4;
      } while (lVar4 < sVar3);
    }
  }
  if (*(long *)(lVar2 + 0x28) != local_98) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcDequantRcLHB(long param_1,float *param_2,ushort param_3)

{
  ushort uVar1;
  float fVar2;
  uint uVar3;
  int iVar4;
  long lVar5;
  
  uVar1 = *(ushort *)(param_1 + 0x52);
  uVar3 = (uint)uVar1;
  if (uVar1 < 0xe) {
    if (uVar3 == 0) {
LAB_0012e0b0:
      iVar4 = (int)*(short *)(param_1 + 0x54);
      fVar2 = 0.015625;
    }
    else {
      if (uVar3 == 1) goto LAB_0012e0bc;
LAB_0012e0c8:
      if (uVar3 - 5 < 6) {
        fVar2 = ((float)(int)(short)uVar1 + 0.5) * 0.125 + -1.0;
        *(undefined2 *)(param_1 + 0x54) = 0;
        goto LAB_0012e0f8;
      }
      iVar4 = (int)*(short *)(param_1 + 0x54);
      fVar2 = 0.0625;
    }
  }
  else {
    if (uVar3 != 0xe) {
      if (uVar3 != 0xf) goto LAB_0012e0c8;
      goto LAB_0012e0b0;
    }
LAB_0012e0bc:
    iVar4 = (int)*(short *)(param_1 + 0x54);
    fVar2 = 0.03125;
  }
  fVar2 = ((float)iVar4 + 0.5) * fVar2 + (float)(int)(short)uVar1 * 0.125 + -1.0;
LAB_0012e0f8:
  *param_2 = fVar2;
  if (1 < (short)param_3) {
    lVar5 = 0;
    do {
      if (lVar5 == 0x1c) {
                    /* WARNING: Subroutine does not return */
        abort();
      }
      L2hcQequantOneRc((long)param_2 + lVar5 + 4,*(undefined2 *)(param_1 + lVar5 + 0x56),
                       *(undefined2 *)(param_1 + lVar5 + 0x58));
      lVar5 = lVar5 + 4;
    } while ((ulong)param_3 * 4 + -4 != lVar5);
  }
  return;
}

void L2hcDequantExcLLB(long p,long h,long out)
{
  unsigned char st[0x30]; memset(st,0,sizeof st);
  *(void**)(st+0x00)=(void*)(p+0xa2);
  *(void**)(st+0x08)=(void*)(p+0x9e);
  *(void**)(st+0x10)=(void*)(p+0xba);
  *(void**)(st+0x18)=(void*)(p+0x47a);
  *(void**)(st+0x20)=(void*)(p+0x83a);
  *(short*)(st+0x28)=0;
  L2hcDequantExc(p,h,out,p+0x438c,st);
}

void L2hcDequantRcLLB(long param_1,float *param_2,ushort param_3)

{
  ushort uVar1;
  float fVar2;
  uint uVar3;
  int iVar4;
  long lVar5;
  
  uVar1 = *(ushort *)(param_1 + 0x12);
  uVar3 = (uint)uVar1;
  if (uVar1 < 0xe) {
    if (uVar3 == 0) {
LAB_0012df90:
      iVar4 = (int)*(short *)(param_1 + 0x14);
      fVar2 = 0.015625;
    }
    else {
      if (uVar3 == 1) goto LAB_0012df9c;
LAB_0012dfa8:
      if (uVar3 - 7 < 2) {
        fVar2 = ((float)(int)(short)uVar1 + 0.5) * 0.125 + -1.0;
        *(undefined2 *)(param_1 + 0x14) = 0;
        goto LAB_0012dfd8;
      }
      iVar4 = (int)*(short *)(param_1 + 0x14);
      fVar2 = 0.0625;
    }
  }
  else {
    if (uVar3 != 0xe) {
      if (uVar3 != 0xf) goto LAB_0012dfa8;
      goto LAB_0012df90;
    }
LAB_0012df9c:
    iVar4 = (int)*(short *)(param_1 + 0x14);
    fVar2 = 0.03125;
  }
  fVar2 = ((float)iVar4 + 0.5) * fVar2 + (float)(int)(short)uVar1 * 0.125 + -1.0;
LAB_0012dfd8:
  *param_2 = fVar2;
  if (1 < (short)param_3) {
    lVar5 = 0;
    do {
      if (lVar5 == 0x3c) {
                    /* WARNING: Subroutine does not return */
        abort();
      }
      L2hcQequantOneRc((long)param_2 + lVar5 + 4,*(undefined2 *)(param_1 + lVar5 + 0x16),
                       *(undefined2 *)(param_1 + lVar5 + 0x18));
      lVar5 = lVar5 + 4;
    } while ((ulong)param_3 * 4 + -4 != lVar5);
  }
  return;
}

void L2hcFastDecLTP(long param_1,ushort param_2,ushort param_3)

{
  ulong uVar1;
  short sVar2;
  int iVar3;
  long lVar4;
  code *pcVar5;
  float *pfVar6;
  long lVar7;
  ulong uVar8;
  ulong uVar9;
  ulong uVar10;
  long lVar11;
  void *__s;
  float fVar12;
  float local_420 [242];
  long local_58;
  
  lVar4 = tpidr_el0;
  local_58 = *(long *)(lVar4 + 0x28);
  L2hcDequantLtpFast(param_1,param_1 + 0x326c,param_1 + 0x3274);
  if (*(short *)(param_1 + 0x92) == 0) {
    if (0 < (short)param_3) {
      uVar9 = 0;
      __s = (void *)(param_1 + 0x3788);
      do {
        if (uVar9 == 2) goto LAB_0012f640;
        if (0 < (short)param_2) {
          memset(__s,0,(ulong)param_2 << 2);
        }
        uVar9 = uVar9 + 1;
        __s = (void *)((long)__s + 0x844);
      } while (param_3 != uVar9);
    }
  }
  else if (0 < (short)param_3) {
    iVar3 = (int)(short)param_2;
    uVar10 = (ulong)param_2;
    uVar9 = 0;
    lVar11 = param_1 + 0x3788;
    do {
      if (uVar9 == 2) {
LAB_0012f640:
                    /* WARNING: Subroutine does not return */
        abort();
      }
      sVar2 = *(short *)(param_1 + uVar9 * 2 + 0x3274);
      if (0 < iVar3) {
        uVar8 = 0;
        do {
          fVar12 = *(float *)(lVar11 + (long)sVar2 * -4 + uVar8 * 4);
          *(float *)(lVar11 + uVar8 * 4) = fVar12;
          if (uVar8 == 0xf1) goto LAB_0012f640;
          uVar1 = uVar8 + 1;
          if ((uVar1 & 0x3fffffffffffffff) == 0xf2) goto LAB_0012f644;
          local_420[uVar8 + 1] = fVar12;
          uVar8 = uVar1;
        } while (uVar10 != uVar1);
      }
      local_420[0] = *(float *)(param_1 + uVar9 * 0x844 + 0x3784);
      if (0xf1 < iVar3 + 1U) goto LAB_0012f640;
      local_420[iVar3 + 1U] =
           *(float *)(param_1 + uVar9 * 0x844 + 0x3788 + (long)(iVar3 - sVar2) * 4);
      if (0 < iVar3) {
        uVar8 = 0;
        pfVar6 = local_420 + 2;
        do {
          if (uVar8 == 0xf0) goto LAB_0012f640;
          if ((uVar8 + 2 & 0x3fffffffffffffff) == 0xf2) {
LAB_0012f644:
                    /* WARNING: Does not return */
            pcVar5 = (code *)SoftwareBreakpoint(1,0x12f648);
            (*pcVar5)();
          }
          *(float *)(lVar11 + uVar8 * 4) = pfVar6[-2] * 0.25 + pfVar6[-1] * 0.5 + *pfVar6 * 0.25;
          uVar8 = uVar8 + 1;
          pfVar6 = pfVar6 + 1;
        } while (uVar10 != uVar8);
        if (0 < iVar3) {
          fVar12 = *(float *)(param_1 + uVar9 * 4 + 0x326c);
          lVar7 = 0;
          do {
            *(float *)(lVar11 + lVar7) = fVar12 * *(float *)(lVar11 + lVar7);
            lVar7 = lVar7 + 4;
          } while (uVar10 * 4 - lVar7 != 0);
        }
      }
      uVar9 = uVar9 + 1;
      lVar11 = lVar11 + 0x844;
    } while (uVar9 != param_3);
  }
  if (*(long *)(lVar4 + 0x28) != local_58) {
                    /* WARNING: Subroutine does not return */
    abort();
  }
  return;
}

void L2hcQmfAllpass(float param_1,undefined8 param_2,undefined4 param_3,float *param_4,
                   float *param_5)

{
  uint uVar1;
  long lVar2;
  code *pcVar3;
  long lVar4;
  float fVar5;
  float fVar6;
  float local_7d8 [480];
  long local_58;
  
  lVar2 = tpidr_el0;
  local_58 = *(long *)(lVar2 + 0x28);
  L2hcCopyFvec(param_2,local_7d8,param_3);
  uVar1 = (uint)(short)param_3;
  *param_4 = (*param_5 + local_7d8[0] * param_1) - param_5[1] * param_1;
  if (uVar1 - 1 < 0x1e0) {
    *param_5 = local_7d8[uVar1 - 1];
    fVar5 = *param_4;
    param_5[1] = fVar5;
    if (1 < (int)uVar1) {
      lVar4 = 4;
      do {
        if (lVar4 == 0x780) goto LAB_00114e28;
        if (lVar4 == 0x780) {
                    /* WARNING: Does not return */
          pcVar3 = (code *)SoftwareBreakpoint(1,0x114e30);
          (*pcVar3)();
        }
        fVar6 = *(float *)((long)local_7d8 + lVar4);
        fVar5 = (local_7d8[0] + fVar6 * param_1) - fVar5 * param_1;
        *(float *)((long)param_4 + lVar4) = fVar5;
        lVar4 = lVar4 + 4;
        param_5[1] = fVar5;
        local_7d8[0] = fVar6;
      } while ((ulong)uVar1 * 4 - lVar4 != 0);
    }
    if (*(long *)(lVar2 + 0x28) == local_58) {
      return;
    }
                    /* WARNING: Subroutine does not return */
    abort();
  }
LAB_00114e28:
                    /* WARNING: Subroutine does not return */
  abort();
}

void L2HCDelayCompensateLEFT(float param_1,long param_2,ushort param_3,ushort param_4)

{
  short sVar1;
  int iVar2;
  uint uVar3;
  uint uVar4;
  short sVar5;
  int iVar6;
  int iVar7;
  long lVar8;
  code *pcVar9;
  ulong uVar10;
  float *pfVar11;
  int iVar12;
  float *pfVar13;
  float *pfVar14;
  float fVar15;
  float fVar16;
  float fVar17;
  float afStack_f58 [960];
  long local_58;
  
  lVar8 = tpidr_el0;
  local_58 = *(long *)(lVar8 + 0x28);
  L2hcCopyFvec(param_2,afStack_f58,param_4);
  iVar12 = (int)(short)param_4;
  iVar6 = (int)(short)param_3;
  if (0 < iVar12) {
    uVar10 = 0;
    do {
      if ((long)uVar10 < (long)(short)param_3) {
        fVar17 = (float)(int)(short)uVar10 + param_1;
      }
      else {
        { float base_f = (float)(iVar12 - (short)param_3) - param_1;
          double ratio = ((double)base_f + -1.0) / (double)((iVar12 - (short)param_3) + -1);
          float slope = (float)ratio;
          float t0 = (float)iVar6 + param_1;
          fVar17 = t0 + slope * (float)((int)uVar10 - iVar6); }
      }
      uVar3 = (int)fVar17;
      if ((int)fVar17 <= (int)param_1) {
        uVar3 = (int)param_1;
      }
      sVar5 = (short)uVar3;
      iVar7 = (int)sVar5;
      iVar2 = iVar7 + 1;
      uVar4 = iVar12 - 1U;
      if (iVar2 < (int)(iVar12 - 1U)) {
        uVar4 = iVar7 + 1;
      }
      sVar1 = (short)uVar4;
      fVar16 = 0.5;
      fVar15 = 0.5;
      if (iVar2 == sVar1) {
        fVar16 = ((float)iVar7 - fVar17) + 1.0;
        fVar15 = (fVar17 - (float)iVar2) + 1.0;
      }
      if ((0x3bf < (ulong)(long)sVar5) || (0x3bf < (ulong)(long)sVar1)) {
                    /* WARNING: Subroutine does not return */
        abort();
      }
      if ((((0xf00 < (ulong)((long)((ulong)uVar3 << 0x30) >> 0x2e)) ||
           ((ulong)uVar3 << 0x30 == 0x3c0000000000000)) ||
          (0xf00 < (ulong)((long)((ulong)uVar4 << 0x30) >> 0x2e))) ||
         ((ulong)uVar4 << 0x30 == 0x3c0000000000000)) {
                    /* WARNING: Does not return */
        pcVar9 = (code *)SoftwareBreakpoint(1,0x12b228);
        (*pcVar9)();
      }
      *(float *)(param_2 + uVar10 * 4) = fVar16 * afStack_f58[sVar5] + fVar15 * afStack_f58[sVar1];
      uVar10 = uVar10 + 1;
    } while (param_4 != uVar10);
  }
  if (0 < iVar6) {
    uVar10 = 0;
    pfVar11 = (float *)(param_2 + 8);
    do {
      fVar17 = 0.0;
      iVar12 = -3;
      pfVar13 = pfVar11;
      pfVar14 = (float *)&DAT_00110238;
      do {
        fVar16 = *pfVar14;
        uVar3 = (int)uVar10 + iVar12;
        if ((int)uVar3 < 0) {
          fVar15 = -*pfVar13;
        }
        else {
          fVar15 = *(float *)(param_2 + (ulong)uVar3 * 4);
        }
        iVar12 = iVar12 + 1;
        pfVar14 = pfVar14 + 1;
        fVar17 = fVar17 + fVar16 * fVar15;
        pfVar13 = pfVar13 + -1;
      } while (iVar12 != 4);
      fVar16 = *(float *)(param_2 + uVar10 * 4);
      { float s0 = (float)(1.0 / ((double)iVar6 - 1.0)); float tf = s0 * (float)(int)(short)uVar10;
        float df = fVar17 - fVar16;
        double dd = (1.0 - (double)tf) * (double)df + (double)fVar16;
        *(float *)(param_2 + uVar10 * 4) = (float)dd; }
      uVar10 = uVar10 + 1;
      pfVar11 = pfVar11 + -1;
    } while (uVar10 != param_3);
  }
  if (*(long *)(lVar8 + 0x28) == local_58) {
    return;
  }
                    /* WARNING: Subroutine does not return */
  abort();
}

void UnfoldMDCT(float *param_1,long param_2,ushort param_3,short param_4,float *param_5)

{
  long lVar1;
  uint uVar2;
  uint uVar3;
  uint uVar4;
  ulong uVar5;
  long lVar6;
  ulong uVar7;
  float *pfVar8;
  int iVar9;
  float *pfVar10;
  
  if (param_4 == 0) {
    uVar4 = (uint)(short)param_3;
    uVar5 = (ulong)uVar4;
    uVar3 = (int)((uint)param_3 << 0x10) >> 0x11;
    if (1 < (int)uVar4) {
      iVar9 = uVar3 - 1;
      uVar2 = uVar3;
      if (iVar9 == 0 || (int)uVar3 < 1) {
        uVar2 = 1;
      }
      uVar7 = (ulong)uVar2;
      pfVar8 = param_5;
      do {
        lVar6 = (long)iVar9;
        uVar7 = uVar7 - 1;
        iVar9 = iVar9 + -1;
        *pfVar8 = -param_1[lVar6];
        pfVar8 = pfVar8 + 1;
      } while (uVar7 != 0);
    }
    if ((int)uVar3 < (int)uVar4) {
      lVar6 = (long)(short)param_3 - (long)(int)uVar3;
      pfVar8 = param_5 + (int)uVar3;
      do {
        lVar6 = lVar6 + -1;
        *pfVar8 = *param_1;
        param_1 = param_1 + 1;
        pfVar8 = pfVar8 + 1;
      } while (lVar6 != 0);
    }
    if (0 < (int)uVar4) {
      pfVar8 = (float *)(param_2 + (long)(int)(uVar4 << 1) * 4);
      do {
        pfVar8 = pfVar8 + -1;
        uVar5 = uVar5 - 1;
        *param_5 = *param_5 * *pfVar8;
        param_5 = param_5 + 1;
      } while (uVar5 != 0);
    }
  }
  else if (param_4 == 1) {
    uVar4 = (uint)(short)param_3;
    uVar5 = (ulong)uVar4;
    uVar3 = (int)((uint)param_3 << 0x10) >> 0x11;
    if (1 < (int)uVar4) {
      uVar2 = uVar3;
      if ((int)uVar3 < 2) {
        uVar2 = 1;
      }
      uVar7 = (ulong)uVar2;
      pfVar8 = param_1;
      pfVar10 = param_5;
      do {
        uVar7 = uVar7 - 1;
        *pfVar10 = *pfVar8;
        pfVar8 = pfVar8 + 1;
        pfVar10 = pfVar10 + 1;
      } while (uVar7 != 0);
    }
    if ((int)uVar3 < (int)uVar4) {
      lVar6 = (long)(short)param_3 - (long)(int)uVar3;
      iVar9 = ~uVar3 + uVar4;
      pfVar8 = param_5 + (int)uVar3;
      do {
        lVar1 = (long)iVar9;
        lVar6 = lVar6 + -1;
        iVar9 = iVar9 + -1;
        *pfVar8 = param_1[lVar1];
        pfVar8 = pfVar8 + 1;
      } while (lVar6 != 0);
    }
    if (0 < (int)uVar4) {
      pfVar8 = (float *)(param_2 + (ulong)param_3 * 4);
      do {
        pfVar8 = pfVar8 + -1;
        uVar5 = uVar5 - 1;
        *param_5 = *param_5 * *pfVar8;
        param_5 = param_5 + 1;
      } while (uVar5 != 0);
    }
  }
  return;
}

float L2hcCorrFvec(long param_1,long param_2,short param_3)
{
  int n=(int)param_3; int i=0;
  volatile float a0=0.f,a1=0.f,a2=0.f,a3=0.f;
  while(i < n-7){
    float *a=(float*)(param_1+4L*i), *b=(float*)(param_2+4L*i);
    a0 = a0 + a[0]*b[0]; a0 = a[1]*b[1] + a0;
    a1 = a1 + a[2]*b[2]; a1 = a[3]*b[3] + a1;
    a2 = a2 + a[4]*b[4]; a2 = a[5]*b[5] + a2;
    a3 = a3 + a[6]*b[6]; a3 = a[7]*b[7] + a3;
    i += 8;
  }
  while(i < n-3){
    float *a=(float*)(param_1+4L*i), *b=(float*)(param_2+4L*i);
    a0 = a0 + a[0]*b[0];
    a1 = a1 + a[1]*b[1];
    a2 = a2 + a[2]*b[2];
    a3 = a3 + a[3]*b[3];
    i += 4;
  }
  volatile float r=(a2+a3)+(a0+a1);
  while(i<n){ r = r + ((float*)(param_1+4L*i))[0]*((float*)(param_2+4L*i))[0]; i++; }
  return r;
}

void L2hcDequantExc(long param_1,long param_2,long param_3,long param_4,void *param_5)

{
  short sVar1;
  short sVar2;
  short sVar3;
  int iVar4;
  short sVar5;
  undefined2 uVar6;
  ulong uVar7;
  long lVar8;
  long lVar9;
  ulong uVar10;
  long lVar11;
  ulong unaff_x25;
  long lVar12;
  long local_a8;
  long local_a0;
  long local_98;
  long local_90;
  long local_80;
  
  unsigned char *pc = (unsigned char *)param_5;
  local_98 = (long)*(void **)(pc + 16);
  local_a0 = (long)*(void **)(pc + 24);
  local_a8 = (long)*(void **)(pc + 32);
  sVar2 = *(short *)(param_2 + 0x12);
  sVar3 = *(short *)(pc + 40);
  L2hcPeakEnvelopDecoding
            ((ulong)CONCAT24(sVar2,CONCAT22(*(undefined2 *)(param_2 + 4),
                                            *(undefined2 *)(param_1 + 2))),param_4,*(void **)pc);
  if (0 < *(short *)(param_2 + 4)) {
    iVar4 = (int)sVar2;
    uVar7 = 0;
    lVar11 = param_1 + 0xc0a;
    local_90 = param_3;
    do {
      L2hcBitSetDec2(param_1,sVar3,uVar7 & 0xffffffff);
      if (0x3b < iVar4) {
        uVar10 = 0;
        lVar8 = 0;
        local_80 = lVar11;
        do {
          sVar2 = (short)uVar10 * 0x3c;
          if (sVar2 < 0x7fc4) {
            lVar9 = 0;
            sVar1 = (short)lVar8;
            lVar12 = local_90 + (long)sVar1 * 4;
            do {
              if (sVar3 == 0) {
                if ((1 < uVar7) || (0xef < (ulong)(lVar8 + lVar9))) goto LAB_0012eaa4;
                uVar6 = *(undefined2 *)(local_80 + lVar9 * 2);
              }
              else {
                uVar6 = 0;
              }
              if (((3 < uVar10) || (1 < uVar7)) || (0xef < (ulong)(lVar8 + lVar9))) {
LAB_0012eaa4:
                    /* WARNING: Subroutine does not return */
                abort();
              }
              unaff_x25 = unaff_x25 & 0xffff000000000000 |
                          (ulong)CONCAT24(*(undefined2 *)(local_a8 + (long)sVar1 * 2 + lVar9 * 2),
                                          CONCAT22(*(undefined2 *)
                                                    (local_a0 + (long)sVar1 * 2 + lVar9 * 2),
                                                   *(undefined2 *)
                                                    (local_98 + (long)sVar1 * 2 + lVar9 * 2)));
              L2hcDequantOneSample
                        (*(float *)(param_4 + uVar7 * 0x10 + uVar10 * 4),lVar12,
                         *(undefined2 *)(param_1 + uVar7 * 2 + 0x43ac),unaff_x25,uVar6);
              sVar5 = (short)lVar9;
              lVar9 = lVar9 + 1;
              lVar12 = lVar12 + 4;
            } while ((short)(sVar1 + sVar5 + 1) < (short)(sVar2 + 0x3c));
          }
          uVar10 = uVar10 + 1;
          lVar8 = lVar8 + 0x3c;
          local_80 = local_80 + 0x78;
        } while (uVar10 != ((ulong)((uint)((ulong)((long)iVar4 * 0x88888889) >> 0x25) -
                                   (iVar4 >> 0x1f)) & 0xffff));
      }
      local_90 = local_90 + 0x3c0;
      uVar7 = uVar7 + 1;
      lVar11 = lVar11 + 0x1e0;
      local_98 = local_98 + 0x1e0;
      local_a0 = local_a0 + 0x1e0;
      local_a8 = local_a8 + 0x1e0;
    } while ((long)uVar7 < (long)*(short *)(param_2 + 4));
  }
  return;
}

void L2hcQequantOneRc(float *param_1,short param_2,short param_3)

{
  int iVar1;
  float fVar2;
  
  iVar1 = (int)param_2;
  if (iVar1 < 4) {
    if (iVar1 < 2) {
      if (param_3 < 2) {
        fVar2 = 10.0;
        goto LAB_0012df18;
      }
      param_3 = param_3 + -2;
      fVar2 = 10.0;
    }
    else {
      if (param_3 < 4) {
        fVar2 = 20.0;
LAB_0012df18:
        fVar2 = ((float)(int)param_3 + 0.5) / fVar2;
        goto LAB_0012df20;
      }
      param_3 = param_3 + -4;
      fVar2 = 20.0;
    }
LAB_0012dedc:
    fVar2 = -(((float)(int)param_3 + 0.5) / fVar2 + (float)((double)iVar1 * DAT_0010fcf8));
  }
  else {
    if (7 < param_3) {
      param_3 = param_3 + -8;
      fVar2 = 40.0;
      goto LAB_0012dedc;
    }
    fVar2 = ((float)(int)param_3 + 0.5) / 40.0;
LAB_0012df20:
    fVar2 = fVar2 + (float)((double)iVar1 * DAT_0010fcf8);
  }
  *param_1 = fVar2;
  return;
}

void L2hcDequantLtpFast(long param_1,float *param_2,short *param_3)

{
  short sVar1;
  float fVar2;
  
  if (*(short *)(param_1 + 0x92) != 0) {
    fVar2 = (float)(((double)(int)*(short *)(param_1 + 0x9a) + 0.5) * DAT_0010fde0 * 0.125 +
                   DAT_0010fdb0);
    *param_2 = fVar2;
    param_2[1] = fVar2;
    sVar1 = *(short *)(param_1 + 0x96) + 0x21;
    *param_3 = sVar1;
    param_3[1] = sVar1;
    return;
  }
  param_2[0] = 0.0;
  param_2[1] = 0.0;
  return;
}

void L2hcBitSetDec2(long param_1,undefined2 param_2,ushort param_3)

{
  long lVar1;
  long lVar2;
  
  switch(param_2) {
  case 0:
    if (1 < param_3) {
LAB_0012e828:
                    /* WARNING: Subroutine does not return */
      abort();
    }
    lVar2 = param_1 + (long)(short)param_3 * 2;
    L2hcSetQ1Prec(*(undefined2 *)(lVar2 + 0x43b0));
    lVar1 = 0x43b4;
    break;
  case 1:
    if (1 < param_3) goto LAB_0012e828;
    lVar2 = param_1 + (long)(short)param_3 * 2;
    L2hcSetQ1Prec(*(undefined2 *)(lVar2 + 0x4458));
    lVar1 = 0x445c;
    break;
  case 2:
    if (1 < param_3) goto LAB_0012e828;
    lVar2 = param_1 + (long)(short)param_3 * 2;
    L2hcSetQ1Prec(*(undefined2 *)(lVar2 + 0x44a0));
    lVar1 = 0x44a4;
    break;
  case 3:
    if (1 < param_3) goto LAB_0012e828;
    lVar2 = param_1 + (long)(short)param_3 * 2;
    L2hcSetQ1Prec(*(undefined2 *)(lVar2 + 0x44e8));
    lVar1 = 0x44ec;
    break;
  default:
    goto switchD_0012e764_caseD_4;
  }
  *(undefined2 *)(param_1 + (long)(short)param_3 * 2 + 0x43ac) = *(undefined2 *)(lVar2 + lVar1);
switchD_0012e764_caseD_4:
  return;
}

void L2hcDequantOneSample(float param_1,float *param_2,ushort param_3,ulong param_4,short param_5)

{
  int iVar1;
  float fVar2;
  float fVar3;
  
  iVar1 = (int)param_4 >> 0x10;
  if ((short)param_3 < 1) {
    double dq = (double)(int)param_5 * 0.25;
    double t = ((double)iVar1 + 0.5) + dq;
    fVar3 = (float)(t * (double)DAT_00136680);
  }
  else {
    float term1 = DAT_00136680 * (float)iVar1;
    int iVar2 = (int)(param_4 >> 0x10) >> 0x10;
    float norm = *(float *)(PTR_Q2I_NORM6_00136688 + (ulong)param_3 * 4);
    double dq = (double)(int)param_5 * 0.25;
    double t = ((double)iVar2 + 0.5) + dq;
    fVar3 = term1 + (float)(t * (double)norm);
  }
  fVar2 = -(fVar3 * param_1);
  if ((param_4 & 0xffff) != 0) {
    fVar2 = fVar3 * param_1;
  }
  
  *param_2 = fVar2;
  return;
}

void L2hcPeakEnvelopDecoding(ulong param_1,float *param_2,short *param_3)

{
  undefined4 *puVar1;
  uint uVar2;
  short sVar3;
  long lVar4;
  short sVar5;
  int iVar6;
  ulong uVar7;
  float *pfVar8;
  short *psVar9;
  double dVar10;
  
  iVar6 = (int)(param_1 >> 0x10);
  uVar2 = (iVar6 >> 0x10) / 0x3c;
  sVar3 = (short)uVar2;
  if ((param_1 & 0xffff) == 0) {
    if (0 < sVar3) {
      uVar7 = (ulong)(uVar2 & 0xffff);
      pfVar8 = param_2;
      do {
        dVar10 = l2hc_legacy_pow10((int)*param_3);
        uVar7 = uVar7 - 1;
        *pfVar8 = (float)(dVar10 + -1.0);
        param_3 = param_3 + 1;
        pfVar8 = pfVar8 + 1;
      } while (uVar7 != 0);
    }
    if (0x3bffff < iVar6) {
      if ((int)uVar2 < 2) {
        uVar2 = 1;
      }
      lVar4 = 0;
      do {
        if (lVar4 == 0x10) {
                    /* WARNING: Subroutine does not return */
          abort();
        }
        puVar1 = (undefined4 *)((long)param_2 + lVar4);
        lVar4 = lVar4 + 4;
        puVar1[4] = *puVar1;
      } while ((ulong)uVar2 * 4 - lVar4 != 0);
    }
  }
  else if (0xffff < (int)param_1) {
    if (sVar3 < 2) {
      uVar2 = 1;
    }
    sVar5 = 0;
    do {
      if (0 < sVar3) {
        psVar9 = param_3 + (long)sVar5 * 4;
        pfVar8 = param_2 + (long)sVar5 * 4;
        uVar7 = (ulong)uVar2 & 0xffff;
        do {
          dVar10 = l2hc_legacy_pow10((int)*psVar9);
          uVar7 = uVar7 - 1;
          *pfVar8 = (float)(dVar10 + -1.0);
          psVar9 = psVar9 + 1;
          pfVar8 = pfVar8 + 1;
        } while (uVar7 != 0);
      }
      sVar5 = sVar5 + 1;
    } while ((int)sVar5 < (int)param_1 >> 0x10);
  }
  return;
}

void L2hcSetQ1Prec(uint param_1)

{
  if (((param_1 & 0xffff) < 7) && ((0x79U >> (ulong)(param_1 & 0x1f) & 1) != 0)) {
    g_q2val_bits = *(uint32_t *)((l2hc_ro_data_fcb8 + 0x600) + (long)(short)param_1 * 4);
    g_q2i_cur = g_q2i_norm[(short)param_1];
  }
  return;
}




void L2hcInitOnlyDecoder(long param_1,long param_2)
{
  long lVar1;
  undefined4 uVar2;
  undefined2 *puVar3;
  long lVar4;
  long lVar5;
  L2hcInitDecIndex((void*)param_2);
  L2hcInitDecRequiredState(param_1,param_2);
  uVar2 = *(undefined4*)((l2hc_ro_data_fcb8 + 0x384));
  if (0 < *(short *)(param_1 + 4)) {
    lVar4 = param_2 + 0x438c;
    lVar5 = 0;
    puVar3 = (undefined2 *)(param_2 + 0x43b4);
    do {
      if (lVar5 == 2) abort();
      L2hcInitFvec(uVar2,lVar4,4);
      puVar3[-4] = 0; puVar3[-2] = 0; *puVar3 = 0;
      lVar5 = lVar5 + 1; lVar4 = lVar4 + 0x10; puVar3 = puVar3 + 1;
    } while (lVar5 < *(short *)(param_1 + 4));
    if (0 < *(short *)(param_1 + 4)) {
      lVar4 = param_2 + 0x4438; lVar5 = -2; puVar3 = (undefined2 *)(param_2 + 0x445c);
      do {
        if (lVar5 == 0) abort();
        L2hcInitFvec(uVar2,lVar4,4);
        puVar3[-2] = 0; *puVar3 = 0;
        lVar1 = lVar5 + 3; lVar5 = lVar5 + 1; lVar4 = lVar4 + 0x10; puVar3 = puVar3 + 1;
      } while (lVar1 < *(short *)(param_1 + 4));
      if (0 < *(short *)(param_1 + 4)) {
        lVar4 = param_2 + 0x4460; lVar5 = -2; puVar3 = (undefined2 *)(param_2 + 0x44a4);
        do {
          if (lVar5 == 0) abort();
          L2hcInitFvec(uVar2,lVar4,4);
          puVar3[-2] = 0; *puVar3 = 0;
          lVar1 = lVar5 + 3; lVar5 = lVar5 + 1; lVar4 = lVar4 + 0x10; puVar3 = puVar3 + 1;
        } while (lVar1 < *(short *)(param_1 + 4));
        if (0 < *(short *)(param_1 + 4)) {
          lVar4 = param_2 + 0x44a8; lVar5 = -2; puVar3 = (undefined2 *)(param_2 + 0x44ec);
          do {
            if (lVar5 == 0) abort();
            L2hcInitFvec(uVar2,lVar4,4);
            puVar3[-2] = 0; *puVar3 = 0;
            lVar1 = lVar5 + 3; lVar5 = lVar5 + 1; lVar4 = lVar4 + 0x10; puVar3 = puVar3 + 1;
          } while (lVar1 < *(short *)(param_1 + 4));
        }
      }
    }
  }
  return;
}




