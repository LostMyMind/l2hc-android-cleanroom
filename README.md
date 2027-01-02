# L2HC Android Cleanroom

<p align="right">
  <a href="#readme-zh">中文</a> · <a href="#readme-en">English</a>
</p>

---

<a id="readme-zh"></a>

## 中文

### 引用的项目

本项目的编码器源码来自 **[L2HC-native-linux](https://github.com/darakcheeff/L2HC-native-linux)**
（tag `v1.1.1`，commit `b37485f1`），作者 darakcheeff，MIT 许可。
我们在此基础上完成了针对安卓蓝牙栈的适配、与华为原厂编码器的逐位行为对齐，
以及低码率与高采样率路径的收敛修复。
本项目是独立的洁净室实现，不包含华为专有代码，也不依赖华为专有 `libl2hcV2.so`。

### 为什么要做这个项目

在安卓上通过 LSPosed 给蓝牙栈注入 L2HC（vendor codec `0x4c37`）时，
最终需要摆脱对厂商专有编码器 `.so` 的依赖，因此需要一份可合法分发、行为等价的洁净室实现。

华为原厂编码器包含大量严格的浮点舍入、查表和状态决策；即使主体算法正确，
1 ULP 偏差或单个位代价比较的差异，也会导致 gain / frac / 头部字段逐步偏离。
本项目围绕这些边界行为逐项对照华为原厂 SO，目标是在真实音乐和连续播放操作下，
做到逐帧逐字节一致，且不依赖任何逐帧真值注入。

### 现在的进度

- ✅ **标准 28 组矩阵全部通过**：覆盖 44.1 / 48 / 88.2 / 96 kHz × 96 / 128 / 144 / 256 / 320 / 640 / 960 kbps。
  每组使用真实音乐并执行 38 步播放状态机（自然播放、切歌、暂停恢复、上一首/下一首），
  共 2470 帧，与华为原厂 SO 逐帧逐字节对拍，全部 `diffFrames=0`、`diffBytes=0`、`anomalies=0`。
- ✅ **扩展 144 组与边界 120 组完整矩阵通过**：扩展矩阵覆盖 160 / 192 / 224 / 288 / 384 / 480 / 512 / 768 / 896 kbps，以及 97 / 129 / 191 / 255 / 299 / 321 / 641 / 961 kbps 等奇数和分档边界码率；边界矩阵覆盖 44.1 / 48 / 88.2 / 96 kHz × 16 / 24 / 32-bit × 立体声 96 / 97 / 127 / 128 / 129 kbps、单声道 48 / 49 / 63 / 64 / 65 kbps。每组均执行完整 38 步、2470 帧播放状态机，全部 `diffFrames=0`、`diffBytes=0`、`anomalies=0`。
- ✅ **全整数码率穷举扫描通过**：覆盖所有有效整数码率，立体声 96–996 kbps、单声道 48–498 kbps，结合 44.1 / 48 / 88.2 / 96 kHz 与 16 / 24 / 32-bit 输入共 16,224 组，每组 750 帧与华为原厂 SO 逐帧对拍，全部 `diffFrames=0`、`diffBytes=0`。扫描定位的 37 组历史差异（按声道 w23 代价阈值与 HWSF/SF 计算偏差）已修复并全部复测归零。
- ✅ **解码器 6 个公开 ABI 已实现**：补齐 `AudioL2hcDecGetSize` / `AudioL2hcDecInit` / `AudioL2hcDecSetParam` / `AudioL2hcDecApply` / `AudioL2hcDecGetParam` / `AudioL2hcDecGetVersion`，支持 44.1 / 48 / 88.2 / 96 kHz、单/双声道、16/24/32-bit PCM 输出，以及 96 kHz 高成本码率下的双单声道子流；参数默认值、错误码顺序、对齐校验、帧头校验、帧后 `GetParam` 与 `out_bytes` 语义均按原厂 ABI 对齐。其中 `AudioL2hcDecGetVersion` 按原厂语义写入 96 字节版本块（`L2HC2.0` / `gcc 9.3.0`），空指针返回 -36，未 4 字节对齐返回 -37。host 上 12 组/12 组原厂对拍向量（含单声道、88.2k 高码率、16/24/32-bit 和 96k 双单声道）均逐字节一致（`diffBytes=0`）；arm64 真机抽测 48k 与 96k 各 30 帧同样逐字节一致。
- ✅ **编码器最后 1 个公开 ABI 已补齐**：新增 `AudioL2hcEncGetVersion`，空指针返回 -41、未 4 字节对齐返回 -42，对齐时写入与原厂相同的 96 字节版本块（`L2HC2.0` / `gcc 9.3.0`）；分析机 unidbg 对拍与原厂逐字节一致。当前共导出 12 个公开 ABI 符号（6 个 `AudioL2hcEnc*` + 6 个 `AudioL2hcDec*`）。
- ✅ **分析机长测通过**：在 `10.10.10.188` 上用 unidbg 对原厂 SO 与洁净室 SO 逐帧对拍 4800 条流、共 115200 帧；覆盖随机格式/长度切换、合法格式变异真实编码负载、128 帧连续流，`mismatch=0`、`crashmatch=0`；最终修复构建上复跑同样全部通过。
- ✅ **Host 回归通过**：统一 host 编码器回归 23 / 23 通过，码率切换回归 2 / 2 通过；另补充 host 参数缓冲对齐与 `SetParam` 返回值检查。
- ✅ **独立实现**：纯 C 洁净室代码，运行时不需要华为原厂 SO，不使用逐帧真值注入。
- ✅ **离线收尾完成**：正式源码树 `l2hc-native/unified/` 已移除逐帧 oracle/注入块与调试文件 I/O，
  `build_so.sh` 可从源码可复现构建 arm64 生产 SO（导出 6 个 `AudioL2hcEnc*` + 6 个 `AudioL2hcDec*` 共 12 个 ABI 符号、启用加固与符号裁剪），
  并补充 `CLEANROOM.md`、更新 unified 文档及 host 矩阵回归脚本；洁净室许可说明见 `CLEANROOM.md`。
- ✅ **真机基础链路已验证**：生产 SO 可通过 CodecInjector 外置加载，在小米 HyperOS 4 + FreeClip 2 上完成 L2HC 连接与播放验证；最终修复构建的完整真机回归将在发布前补跑。
- ✅ **v1.0.0 首个可用发布（encoder-only）**：该 tag 发布仅包含 5 个 `AudioL2hcEnc*` 编码 ABI，手机侧 A2DP 编码链路可独立替代原厂编码器；当前 `dev` 分支已在其后补齐 `AudioL2hcEncGetVersion` 与 6 个 `AudioL2hcDec*` 解码 ABI，共 12 个 ABI 符号，尚未合并/发布到新的 tag。

结论：**L2HC 编码器与解码器在已测配置范围内均已达到与华为原厂逐帧逐字节等价的“全原生收敛”**；主 28 组、扩展 144 组、边界 120 组、16,224 组全整数码率穷举扫描、解码器长测与 host 回归全部通过。`v1.0.0` 是 encoder-only 的可用里程碑，当前 `dev` 分支已补齐完整 12 个公开编码/解码 ABI 并收敛全码率差异，完成发布前最终真机回归后即可进入下一次发布。

### 如何在安卓上体验

本项目是 L2HC 编解码器实现。要在真机上听到它的效果，需要配合我们的
**CodecInjector 蓝牙注入项目**：

🔗 **[github.com/LostMyMind/CodecInjectorL2HC](https://github.com/LostMyMind/CodecInjectorL2HC)**（用 `main` 分支）

它是 [wxxsfxyzm/CodecInjector](https://github.com/wxxsfxyzm/CodecInjector) 的 L2HC 版本 fork
——上游尚未合并 L2HC，所以要用这个 fork 的 `main` 分支，而不是上游仓库。
该项目是一个 LSPosed 模块，把 L2HC 注入安卓蓝牙栈，并支持加载洁净室编码器 so。
装机与构建说明见 `README.md`、`CLEANROOM.md` 与 `l2hc-native/unified/README.md`；
逐位分析工具见 `tools/unidbg-analysis/`。

### 环境门槛

- **LSPosed / libxposed API 102**（`api-102`，需要对应的 LSPosed 版本）
- **小米 HyperOS 4**（MIUI 蓝牙栈，本项目在其上验证；设备为小米 17 Pro Max，
  Android 17 / API 37）
- 一台已 root、可安装 LSPosed 模块的小米设备，以及一副支持 L2HC 的蓝牙耳机
  （验证用 HUAWEI FreeClip 2）

---

<a id="readme-en"></a>

## English

### Based on

The encoder source comes from **[L2HC-native-linux](https://github.com/darakcheeff/L2HC-native-linux)**
(tag `v1.1.1`, commit `b37485f1`) by darakcheeff, MIT licensed.
On top of it we added Android Bluetooth stack adaptation, bit-exact behavior alignment
against Huawei's vendor encoder, and convergence fixes for low-bitrate and high-sample-rate paths.
This project is an independent clean-room implementation, contains no Huawei proprietary code,
and does not depend on Huawei's proprietary `libl2hcV2.so`.

### Why this project

To inject L2HC (vendor codec `0x4c37`) into the Android Bluetooth stack via LSPosed
without depending on the vendor's proprietary encoder `.so`, a legally redistributable,
behaviorally equivalent clean-room implementation is needed.

Huawei's vendor encoder relies on many strict floating-point rounding, lookup, and state
decisions. Even with the main algorithm correct, a 1 ULP difference or a single bit-cost
comparison mismatch can shift gain / frac / header fields. This project compares those
boundary behaviors against Huawei's vendor SO, aiming for frame-by-frame, byte-for-byte
equality on real music and continuous playback operations, without per-frame ground-truth injection.

### Current status

- ✅ **Full 28-combination matrix passes**: 44.1 / 48 / 88.2 / 96 kHz ×
  96 / 128 / 144 / 256 / 320 / 640 / 960 kbps. Each combination uses real music and a
  38-step playback state machine (natural playback, track switches, pause/resume,
  previous/next), totaling 2470 frames, compared frame-by-frame against Huawei's vendor SO
  with `diffFrames=0`, `diffBytes=0`, `anomalies=0` across the board.
- ✅ **Extended 144-combination and boundary 120-combination matrices pass**:
  the extended matrix covers 160 / 192 / 224 / 288 / 384 / 480 / 512 / 768 / 896 kbps,
  plus odd and tier-boundary rates including 97 / 129 / 191 / 255 / 299 / 321 / 641 / 961 kbps;
  the boundary matrix covers 44.1 / 48 / 88.2 / 96 kHz × 16 / 24 / 32-bit × stereo
  96 / 97 / 127 / 128 / 129 kbps and mono 48 / 49 / 63 / 64 / 65 kbps. Every combination runs
  the full 38-step, 2470-frame playback state machine with `diffFrames=0`, `diffBytes=0`,
  and `anomalies=0`.
- ✅ **Exhaustive valid integer-bitrate sweep passes**: all valid integer rates — stereo
  96–996 kbps and mono 48–498 kbps — across 44.1 / 48 / 88.2 / 96 kHz and 16 / 24 / 32-bit
  inputs were tested in 16,224 combinations, 750 frames each, against Huawei's vendor SO:
  every combination has `diffFrames=0` and `diffBytes=0`. The 37 historical discrepancies
  found by the sweep (per-channel w23 cost threshold and HWSF/SF calculation differences)
  were fixed and re-verified to zero.
- ✅ **Decoder ABI implemented (6 symbols)**: `AudioL2hcDecGetSize` / `AudioL2hcDecInit` /
  `AudioL2hcDecSetParam` / `AudioL2hcDecApply` / `AudioL2hcDecGetParam` /
  `AudioL2hcDecGetVersion` are implemented,
  covering 44.1 / 48 / 88.2 / 96 kHz, mono/stereo, 16/24/32-bit PCM output, and the 96 kHz
  high-cost dual-mono-substream path. Defaults, error-code ordering, alignment checks,
  frame-header validation, post-frame `GetParam`, and `out_bytes` semantics match the
  vendor ABI. `AudioL2hcDecGetVersion` writes the vendor-aligned 96-byte version block (`L2HC2.0` /
  `gcc 9.3.0`), returning -36 for null and -37 for non-4-byte-aligned output. All 12/12 reference vectors on host (including mono, 88.2k high bitrate,
  16/24/32-bit, and 96k dual-mono) are byte-identical (`diffBytes=0`); spot checks of
  30-frame 48k and 96k streams on an arm64 device are also byte-identical.
- ✅ **Last missing encoder ABI implemented**: added `AudioL2hcEncGetVersion` (returns -41 for null,
  -42 for non-4-byte-aligned output, and writes the vendor-identical 96-byte version block
  `L2HC2.0` / `gcc 9.3.0` when aligned); verified byte-identical to the vendor SO by the analysis-machine unidbg probe. The library now exports 12 public ABI
  symbols (six `AudioL2hcEnc*` + six `AudioL2hcDec*`).
- ✅ **Long differential run passed on the analysis machine**: unidbg compared the vendor SO and
  clean-room SO frame-by-frame over 4,800 streams / 115,200 frames on `10.10.10.188`, covering
  random format/length switching, mutated real encoder payloads with valid formats, and 128-frame
  continuous streams, with `mismatch=0` and `crashmatch=0`; the final fixed build was rerun with
  the same pass result.
- ✅ **Host regression passes**: the unified host encoder regression passes 23 / 23 checks and the
  bitrate-switch regression passes 2 / 2 checks; host parameter-buffer alignment and `SetParam`
  return-value checks were also added.
- ✅ **Independent implementation**: pure C clean-room code, no runtime dependency on Huawei's
  vendor SO, and no per-frame ground-truth injection.
- ✅ **Offline release prep complete**: the production tree `l2hc-native/unified/` has no
  per-frame oracle/injection blocks or debug file I/O; `build_so.sh` reproducibly builds the
  arm64 production SO exporting twelve ABI symbols (six `AudioL2hcEnc*` + six `AudioL2hcDec*`)
  with hardening flags and stripped symbols;
  `CLEANROOM.md`, unified docs, and the host matrix regression script were added.
- ✅ **Basic real-device path verified**: the production SO loads externally via CodecInjector and
  completes L2HC connection and playback on Xiaomi HyperOS 4 + FreeClip 2; a full device regression
  on the final fixed build will be run before release.
- ✅ **v1.0.0 first usable release (encoder-only)**: that tagged release exports only the five
  `AudioL2hcEnc*` encoder ABI symbols and can replace the vendor encoder on the phone's A2DP
  transmit path; the current `dev` branch adds `AudioL2hcEncGetVersion` and the six
  `AudioL2hcDec*` decoder ABI symbols after that tag (12 public ABI symbols total), and has not
  yet been merged into `main` or tagged as a new release.

Bottom line: **both the L2HC encoder and decoder cores have reached full native convergence,
behaviorally equivalent to Huawei's vendor implementation within the tested configuration range**;
the primary 28, extended 144, boundary 120, exhaustive 16,224-combination integer-bitrate sweep,
decoder long-run fuzz, and host regressions all pass. `v1.0.0` is the encoder-only usable
milestone; the current `dev` branch completes all 12 public encoder/decoder ABI symbols and all
bit-exact fixes, and is ready for the next release after the final pre-release device regression.

### Trying it on Android

This project is an L2HC encoder/decoder implementation. To hear it on a real device,
use our **CodecInjector** LSPosed injection project:

🔗 **[github.com/LostMyMind/CodecInjectorL2HC](https://github.com/LostMyMind/CodecInjectorL2HC)** (use the `main` branch)

It is an L2HC fork of [wxxsfxyzm/CodecInjector](https://github.com/wxxsfxyzm/CodecInjector) —
the upstream has not merged L2HC yet, so use this fork's `main` branch, not the upstream repo.
It injects L2HC into the Android Bluetooth stack and can load the clean-room encoder/decoder `.so`.
See `README.md`, `CLEANROOM.md`, and `l2hc-native/unified/README.md` for build and deployment notes;
bit-level analysis tools are in `tools/unidbg-analysis/`.

### Requirements

- **LSPosed / libxposed API 102** (a matching LSPosed build)
- **Xiaomi HyperOS 4** (the MIUI Bluetooth stack this was validated on; test device:
  Xiaomi 17 Pro Max, Android 17 / API 37)
- A rooted Xiaomi device able to install LSPosed modules, and an L2HC-capable
  Bluetooth headset (validation used HUAWEI FreeClip 2)