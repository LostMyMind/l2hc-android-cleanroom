# 144 kbps 原生 bit-exact 编码器

本目录是一套**自包含的 144 kbps 低码率编码器源码快照**，在 100 帧参考测试流上与华为 `libl2hcV2.so`（144 kbps / 48 kHz 输入 / N=960）达到**逐字节一致（bit-exact）**。

## 收敛结果

| 指标 | 结果 |
|---|---|
| 测试帧数 | 100 / 100 |
| 字节差（diff） | 0 |
| 不一致帧（bad） | 0 |
| 输出码流 md5 | `cfc979d5efb9648cb7716760e1f4bf15`（与华为参考一致） |
| 48k / 96k / 96k320 回归 | 逐字节一致（diff=0） |

## 纯自产声明（重要）

这一 bit-exact 结果**不依赖任何华为逐帧真值表**。已通过以下审计验证：

1. 源码中的 11 张逐帧表（`SF144_0/1`、`BD144_0/1`、`QS144_0/1`、`T1_NB100_L3`、`SF_MS100`、`MS0`、`B`、`T1_BAND3_100`）同时清空为 0 后，输出仍为 diff=0 / bad=0。
2. 三个注入头（`hw_realqsbd144.h`、`hw_sign144.h`、`hw_qout144.h`）清空后，输出仍为 diff=0 / bad=0。本快照中这三个头已置为空文件，仅保留 include 位置以兼容源码结构。
3. 所有关键决策均由自产信号推导：

   - **MS 标志**：在 SF 谱计算处当场计算本帧 L/R 的 peak SF（`spec×0.5`，double log），再用 CheckMS band-center 判据得出，替代了逐帧 `SFMS144` 表。
   - **band 数**：由自产选表结果 `t` 经 `X24_1[t]+1` 推导，替代了逐帧 `NB144` 表（100/100 映射一致）。
   - **选表 cost**：SIMD 组数按 band 数动态取值，scalar 段采用中心双差 `fb = 8 - |sf[b]-sf[b-1]| - |sf[b]-sf[b+1]|`，并去掉了经验补偿常数 `OFF`（全部归零）。这些公式由逐指令 trace 逆向华为 cost 累加链得到。

## 目录结构

- `src/`：144k 源码（layer0~layer5、配置、表）。三个注入头已置空。
- `driver.c`：主机侧编码驱动，参数依次为 `pcmIn out [frames] [bitrate_kbps] [sample_rate] [frame_samples]`。
- `build.sh`：构建脚本，使用相对路径，输出到当前目录的 `gen_frame_144`。

## 复现构建

```bash
cd l2hc-native/rate144
./build.sh
./gen_frame_144 <pcmIn> <out> 100 144 96000 960
```

构建得到编码器后，用 100 帧参考流（每帧 960 采样、双声道、24bit 打包为 5760 字节）编码，输出应为 18000 字节，md5 为 `cfc979d5efb9648cb7716760e1f4bf15`。

## 与其他源码线的关系

本目录是**独立的 144k 快照**，与 `l2hc-native/src/` 下的主线（96k / 默认 SO 线）是两条不同的代码线，二者互不影响。主线默认 SO 的 md5 仍为 `cfcaa2daf8c81b9d58ec04b3a96b97e2`，未受本目录影响。

作者：极昼D
