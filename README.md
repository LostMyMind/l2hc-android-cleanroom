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
- ✅ **额外码率抽样通过**：包括 160 / 192 / 224 / 288 / 384 / 480 / 512 / 768 / 896 kbps，
  以及 97 / 129 / 191 / 255 / 299 / 321 / 641 / 961 kbps 等奇数和分档边界码率，
  已测组合全部 0 差。
- ✅ **独立实现**：纯 C 洁净室代码，运行时不需要华为原厂 SO，不使用逐帧真值注入。
- ✅ **离线收尾完成**：正式源码树 `l2hc-native/unified/` 已移除逐帧 oracle/注入块与调试文件 I/O，
  `build_so.sh` 可从源码可复现构建 arm64 生产 SO（仅导出 5 个 ABI 符号、启用加固与符号裁剪），
  并补充 `CLEANROOM.md`、更新 unified 文档及 host 矩阵回归脚本；洁净室许可说明见 `CLEANROOM.md`。
- ✅ **真机可用性验证**：重建后的生产 SO 可通过 CodecInjector 外置加载，在小米 HyperOS 4 + FreeClip 2 上完成 L2HC 连接与播放验证。
- ✅ **v1.0.0 首个可用发布（encoder-only）**：本次发布仅包含 5 个 `AudioL2hcEnc*` 编码 ABI，手机侧 A2DP 编码链路可独立替代原厂编码器；不包含 L2HC 解码器，真机长播/切歌/重连等完整回归仍在持续补充。

结论：**L2HC 编码器核心在已测配置范围内已达到与华为原厂编码器行为等价的“全原生收敛”**；
v1.0.0 已具备手机侧编码链路替代能力，后续继续完善真机多场景回归与解码器能力。

### 如何在安卓上体验

本项目本身只是编码器实现。要在真机上听到它的效果，需要配合我们的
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
- ✅ **Additional sampled bitrates pass**: 160 / 192 / 224 / 288 / 384 / 480 / 512 / 768 / 896 kbps,
  plus odd and tier-boundary rates including 97 / 129 / 191 / 255 / 299 / 321 / 641 / 961 kbps;
  all tested combinations have zero differences.
- ✅ **Independent implementation**: pure C clean-room code, no runtime dependency on Huawei's
  vendor SO, and no per-frame ground-truth injection.
- ✅ **Offline release prep complete**: the production tree `l2hc-native/unified/` has no
  per-frame oracle/injection blocks or debug file I/O; `build_so.sh` reproducibly builds the
  arm64 production SO with only the five ABI exports, hardening flags, and stripped symbols;
  `CLEANROOM.md`, unified docs, and the host matrix regression script were added.
- ✅ **Real-device usability verified**: the rebuilt production SO loads externally via CodecInjector
  and completes L2HC connection and playback on Xiaomi HyperOS 4 + FreeClip 2.
- ✅ **v1.0.0 first usable release (encoder-only)**: this release exports only the five
  `AudioL2hcEnc*` encoder ABI symbols and can replace the vendor encoder on the phone's A2DP
  transmit path; it does not include a L2HC decoder, and full device regression coverage
  (long playback, track switching, reconnection) will continue to be expanded.

Bottom line: **the L2HC encoder core has reached full native convergence, behaviorally equivalent
to Huawei's vendor encoder within the tested configuration range**; v1.0.0 is usable for the
phone-side transmit path, with broader device regression and decoder support planned next.

### Trying it on Android

This project is only the encoder implementation. To hear it on a real device,
use our **CodecInjector** LSPosed injection project:

🔗 **[github.com/LostMyMind/CodecInjectorL2HC](https://github.com/LostMyMind/CodecInjectorL2HC)** (use the `main` branch)

It is an L2HC fork of [wxxsfxyzm/CodecInjector](https://github.com/wxxsfxyzm/CodecInjector) —
the upstream has not merged L2HC yet, so use this fork's `main` branch, not the upstream repo.
It injects L2HC into the Android Bluetooth stack and can load the clean-room encoder `.so`.
See `README.md`, `CLEANROOM.md`, and `l2hc-native/unified/README.md` for build and deployment notes;
bit-level analysis tools are in `tools/unidbg-analysis/`.

### Requirements

- **LSPosed / libxposed API 102** (a matching LSPosed build)
- **Xiaomi HyperOS 4** (the MIUI Bluetooth stack this was validated on; test device:
  Xiaomi 17 Pro Max, Android 17 / API 37)
- A rooted Xiaomi device able to install LSPosed modules, and an L2HC-capable
  Bluetooth headset (validation used HUAWEI FreeClip 2)