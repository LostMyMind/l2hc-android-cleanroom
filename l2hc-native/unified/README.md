# 统一 L2HC 编码器（单二进制，按码率动态选配置）

本目录是两条历史代码线合并后的**唯一源码树**：

- 主线 `l2hc-native/src/`：96 kHz（320/640/960 kbps）+ 48 kHz（320/640 kbps）bit-exact
- `l2hc-native/rate144/`：144 kbps 原生 bit-exact 快照

合并前，这两条线是两套独立源码、两套编译期宏、两个二进制，切码率需要换二进制。合并后，**一份源码 + 一组宏编译出一个二进制**，运行时根据 `AudioL2hcEncSetParam` 传入的配置动态选择编码路径。

## 为什么可以合并

1. **状态结构完全一致**：两条线的 `L2hcEncoderState`（`l2hc_layer1_bitwriter.inc`）逐字节相同，码率切换只需改字段，无需换实例布局。
2. **rate144 源码是超集**：它同时包含 96k/48k 全部修复与 144k 原生路径，靠 `st->bitrate_kbps` 运行时守卫分派。实测这一份源码的全宏集二进制同时产出 96k/48k golden 全部 12 档与 144k bit-exact。
3. **逐帧表是死代码**：`SF144_*`/`BD144_*`/`QS144_*`/`B[100]`/`T1_BAND3_100`/`T1_NB100_L3` 全部清空后，96k 与 144k 输出仍逐字节一致。全部决策自产，不依赖任何华为逐帧真值表。

## 运行时码率分派

单一二进制内的分派点（均在源码中以 `st->bitrate_kbps` / `st->frame_samples` 守卫）：

| 配置 | 路径 | 结果 |
|---|---|---|
| 96 kHz, N=960, br=320/640/960 | 96k 高码率路径 | golden 逐字节一致 |
| 48 kHz, N=480, br=320/640/960 | 48k 路径 | golden 逐字节一致（含 960k SIG1/SIG2/sil 32 帧） |
| 96 kHz, N=960, br=96..299 | flag=1 低码率原生路径 | 96–299 全档 2 帧华为 SO bit-exact；t1 96kbps 100 帧 `bf95c9d6` bit-exact |
| 96 kHz, N=960, br=300..996 | flag=0 Common 原生路径 | 除 573、715 两档外全 bit-exact（899/901 全区间） |
| 96 kHz, N=960, br=144 | 144k 原生路径 | `cfc979d5` bit-exact |
| 44.1 kHz, N=480, br=320/640/960 | 44.1k + `hw_mdct480` 路径 | 华为 SO 连续 16/64 帧逐字节一致 |
| 88.2 kHz, N=960, br=320 | 88.2k 路径 | `2e6dc32b` bit-exact |

`set_bdqs_scale` / `lo_active_bands` / cost / SF / 打包等关键决策点均以运行时码率守卫，不在编译期锁定。

**零逐帧注入**：所有常见码率（96/144/320/640/960）的选表、SF、BD/QS、gain/frac、header ms 与量化 M/S 决策全部自产，不依赖任何逐帧真值表。将源码中所有 `[100]` 逐帧表清零后 `verify.sh` 仍 23/23 PASS。96k/144k 的量化 M/S 决策复用华为 `CheckMS@0x1dbb8` 的 w22 判据，与 header ms_flag 严格互补。

**非标准边界**：96 kHz/N960 合成信号 `/tmp/t1_96000_N960.pcm` 在 320/480/640/800 kbps 均华为 SO bit-exact（640k 的 ch0 残差按预算补零，`CLEANROOM_FIX_96K_RES_BUDGET_FILL`）；960k 该信号余 1 bit、t1 全区间余 573/715 两档。

## 构建与验证

两种产物，同一份源码、同一组宏：

```bash
# 1) host 单二进制（用于回归验证）
bash build.sh                                           # 产出 gen_frame_unified
bash verify.sh ./gen_frame_unified /tmp/realmus         # 全码率 bit-exact 回归（分析机）
./gen_frame_unified in.pcm out.bin 100 144 96000 960

# 2) arm64 Android SO（可交付产物，含完整 5 符号 ABI）
bash build_so.sh                                        # 产出 libl2hc_unified.so
#   NDK_CLANG=<path> 可覆盖 clang 路径；导出 GetSize/Init/SetParam/Apply/GetParam
```

`verify_switch.sh` 覆盖双向码率切换（需先 build.sh）：

```bash
bash verify_switch.sh ./build.sh /tmp/realmus/t1.pcm   # 144<->320 双向切换，2/2 PASS
```

`verify.sh` 覆盖 96k 96/100/127/144/320/640/960、48k 320/640/960、88.2k、44.1k
320/640/960 共 23 项，实测 23/23 PASS；双向码率切换 2/2 PASS。

构建宏已关闭三项 trace（`TRACE_LO_SEL`/`TRACE_ROUGH`/`TRACE_HWSF`），码流不变、17/17 仍全过。源码中其余少量裸 `fprintf` 是逆向期调试残留，仅写 stderr、不影响码流或功能。

## 与默认 SO 红线的关系

仓库默认发布 SO 的 md5 红线 `cfcaa2daf8c81b9d58ec04b3a96b97e2` 由根目录
`tools/cleanroom-encoder/build.sh` 对**未改动的** `l2hc-native/src/` 单独以空宏构建。
本目录是一套独立源码树，不修改 `l2hc-native/src/`，因此红线不受影响。

> 注意：曾尝试把本目录源码直接覆盖 `l2hc-native/src/`。宿主 gcc 下数值等价，但 NDK clang
> 下 SO 二进制 md5 会变化（源码文本改变目标码），故放弃该做法，改为独立目录交付。

## 码率切换行为（已对齐华为 SO）

华为 SO 同一实例切码率时，各段码流与独立编码该段**逐字节一致**（帧相位连续，无状态延续）。
本单二进制已完全对齐：`verify_switch.sh` 覆盖 144→320→144 与 320→144→320 双向切换，
切换段与独立基准 diff 全为 0；与华为 SO 实测码流交叉比对也全为 0。

### 修复的两个根因

1. **320 段 byte119 固定字节**：`layer5_apply.inc` 的 `T1_TAIL100[g_dual_frame]` tail
   override 是死代码——`g_dual_frame` 只在 <320 时递增，切到 320 后冻结在上一低码率相位，
   用 `T1_TAIL100[19]=0x75` 覆盖了真实数据。已禁用该 override。
2. **切回段相位错位**：`layer3_psy_quant.inc` 的 `g_dual_frame++` 原先只在 `bitrate<320`
   时执行，320 段不递增导致切回 144 时相位落后 20 帧（影响 `T1_BAND3_100`/`B[100]` 等
   100 项相位表）。已改为所有码率下 `N==960` 均递增。

两处修复均不破坏独立编码：golden 13/13、144k `cfc979d5`、默认 SO 红线 `cfcaa2` 全部保持。

## 采样率收敛状态

- **96 kHz / N=960（144/320/640/960 kbps）、88.2 kHz / N=960（320 kbps）、44.1 kHz / N=480（320/640/960 kbps）**：华为 SO bit-exact 且原生自产（无逐帧真值表依赖）。
- **48 kHz / N=480（320/640 kbps）**：华为 SO bit-exact 且原生自产。三信号（SIG1/SIG2/sil）× 两档码率 96 帧全量逐字节一致；真实 48k 音乐 16 帧亦逐字节一致。收敛由四处统一 N=480 的算法修复达成（见下节）。
- **88.2 kHz / N=960**：已 bit-exact 对齐华为 SO（16/16 帧 diff=0，`2e6dc32b`）。修复两处：
  1. `layer3_psy_quant.inc` band 表选择阈值由 `sample_rate>=96000` 改为 `>=88200`，
     使 88.2k/N960 走 `BAND_960` 而非 `BAND_480`（华为实测）。
  2. `layer2_api.inc` 的 `SR_EXACT_FRAMEBYTES` 预算：精确帧长×8（3480@320k）。
- **44.1 kHz / N=480**：全部码率（320/640/960 kbps）bit-exact 对齐华为 SO。
  连续 16 帧 md5 分别为 `500538c2` / `d65f449f` / `a2986092`，64 帧压力流三档
  全部逐字节一致。320k 收敛由三处修复达成：
  1. `layer2_api.inc` 预算：44.1k 由 `frame_ms`×bitrate（3520）改为精确帧长×8（3480），
     即华为 gain 搜索目标 3473 + self 计数器多出的 7 个头部 bit。
  2. `layer4_pack.inc`：`optimize_and_quantize` 为 N=480 复刻华为 `EncodeMDCT`
     0x20200-0x205c8 两段式 gain 搜索（stage A 粗 bit 二分 + frac 降权，
     stage B 精 bit 递增 frac 收敛），每轮同步写入 `st->global_gain` 与
     `st->frac_gain` 后再量化。
  3. `layer3_psy_quant.inc`：`huawei_diff_sf_flag_perch` 在 N=480 复刻华为
     `CheckDiffSF@0x1e730`，检查全部声道、相邻 SF 对 b=1..30（|diff|>=7 置 0）。
  640/960 kbps 的残差根因是 MDCT 浮点精度：华为 `TransfromTime2Freq` 调用
  `Mdct@0x16670`（FFT240 链），输出再乘 `f32(2/sqrt(960))`；而 self 原用 float32
  cos 表直接 MDCT，约 1e-6 相对误差会在量化半整数边界翻转单个系数（如 640k
  F1 ch0 bin194：华为 7275.998 → q=909，self 7276.004 → q=910）。
  新增 `src/hw_mdct480.h`（clean-room 逐阶段复刻，对华为运行时 dump 五级全 0 diff：
  pretwiddle → permute+FFT10 → TwiddleFFT10X8 → TwiddleFFT80X3 → post），
  由 `CLEANROOM_FIX_48K_HW_MDCT_FFT`（全部 N=480 启用）切换，彻底消除量化边界分歧。
  `verify.sh` 已加入 44.1k 320/640/960 三档连续 16 帧回归。
- **48 kHz / N=480（320/640 kbps）**：复用上述 N=480 MDCT/两段式 gain 搜索/
  全局 diff_sf 规则，另补两处精确标度修复：
  1. `layer5_apply.inc` `CheckMS` 的 `sf_ms` 用 `floorf(logf(peak)*log2(e))` 代替
     强转取整。华为 `GetScaleFactor@0x1d128` 对半幅谱取 `ceil(log2(pk))`；
     self 存储 2× 谱，故 `floor(log2(peak))` 等价，而 C 强转对负值向零截断
     会使高频 SF 偏高 1，导致 rough 计数多 ~1082 bit、F1 gain 失步。
  2. `g_use_hw_mdct480 = (N == 480)` 不再限定 44.1k：华为 FFT240 链对 48k
     同样适用，MDCT 高频底噪由 ~0.5 降至 5e-5，消除 SF 高频段偏差。
  `verify.sh` 48k 6 项已改为华为 SO 真值；SIG1/SIG2/sil 96 帧全量 diff=0。

默认 SO 红线 `cfcaa2` 不受采样率修复影响（独立 NDK 空宏构建）。

作者：小算
