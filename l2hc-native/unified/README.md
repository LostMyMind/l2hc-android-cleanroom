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
| 48 kHz, N=480, br=320/640 | 48k 路径 | golden 逐字节一致 |
| 96 kHz, N=960, br=144 | 144k 原生路径 | `cfc979d5` bit-exact |

`set_bdqs_scale` / `lo_active_bands` / cost / SF / 打包等关键决策点均以运行时码率守卫，不在编译期锁定。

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

`verify.sh` 覆盖 96k 320/640/960、48k 320/640 共 12 档 golden 与 144k 100 帧（`cfc979d5`），共 13 项，实测 13/13 PASS。

构建宏已关闭三项 trace（`TRACE_LO_SEL`/`TRACE_ROUGH`/`TRACE_HWSF`），码流不变、13/13 仍全过。源码中其余少量裸 `fprintf` 是逆向期调试残留，仅写 stderr、不影响码流或功能。

## 与默认 SO 红线的关系

仓库默认发布 SO 的 md5 红线 `cfcaa2daf8c81b9d58ec04b3a96b97e2` 由根目录
`tools/cleanroom-encoder/build.sh` 对**未改动的** `l2hc-native/src/` 单独以空宏构建。
本目录是一套独立源码树，不修改 `l2hc-native/src/`，因此红线不受影响。

> 注意：曾尝试把本目录源码直接覆盖 `l2hc-native/src/`。宿主 gcc 下数值等价，但 NDK clang
> 下 SO 二进制 md5 会变化（源码文本改变目标码），故放弃该做法，改为独立目录交付。

## 码率切换行为（与华为 SO 的差异）

华为 SO 在同一实例内切码率时状态延续：切到 320 kbps 的码流与独立 320 kbps 实例不同
（实测首段 144 一致，切换后 320 段与独立基准差 3553 字节）。本单二进制同样以同一实例
`SetParam` 切码率，切换后 320 段与华为切换后 320 段仅差 20 字节（每帧固定 offset 的
gain/frac 头字段相位，来自 `g_dual_frame` 的 8 帧周期表 `HW_GAIN`/`HW_FRAC`）；切换后
144 段差 312 字节（集中在 2 帧）。这是既有的状态延续对齐问题，独立于本次合并，
记录在案不阻塞合并交付。

作者：小算
