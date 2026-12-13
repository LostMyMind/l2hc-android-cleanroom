# L2HC Android Cleanroom

<p align="right">
  <a href="#readme-zh">中文</a> · <a href="#readme-en">English</a>
</p>

---

<a id="readme-zh"></a>

## 中文

> 📋 换设备/复现环境：本地有 `docs/HANDOVER.md`（含明文凭证，已 gitignore，不随仓库分发）。新设备需从安全渠道重新获取 easytier/SSH 凭证后重建。

**一个用 MIT 许可的洁净室（clean-room）实现，替换安卓蓝牙栈中专有 L2HC 编码器的实验项目。**

> ⚠️ **实验性项目，不可用于日常。** 目前 96 kHz 采样率下的编码存在杂音问题，仍在修复中；
> 48 kHz 可用。不要将本项目的产物打进正式发布的应用。

### 引用的项目

本项目的编码器源码来自 **[L2HC-native-linux](https://github.com/darakcheeff/L2HC-native-linux)**
（tag `v1.1.1`，commit `b37485f1`），作者 darakcheeff，MIT 许可。
我们在此基础上做了针对安卓蓝牙栈的适配、逐位验证与 96 kHz 缺陷的逆向分析。
本项目不是华为专有 `libl2hcV2.so`，也不包含任何华为专有代码。

### 为什么要做这个项目

在安卓上通过 LSPosed 给蓝牙栈注入 L2HC（vendor codec `0x4c37`）时，
最终要摆脱对厂商专有编码器 `.so` 的依赖，就需要一份可合法分发的洁净室实现。

在替换真机上的编码器后我们发现：**48 kHz 采样率下音质正常，但 96 kHz 下
320 / 640 / 960 kbps 全部输出杂音**（在小米 17 Pro Max + HUAWEI FreeClip 2 上实测）。
对照实验确认：同一副耳机、同一条链路，用回华为原厂 so 在 96 kHz 下完全正常
——杂音确定来自洁净室编码器的 960 帧实现。

本项目就是围绕这个问题展开的逆向与修复：把编码器的每一个比特级决策
（频谱、缩放因子、量化、Huffman 表选择、位打包等）逐一对照华为真值，
目标是在 96 kHz 下也做到逐字节一致，从而彻底消除杂音。

### 现在的进度

- ✅ **48 kHz**：三档码率（320 / 640 / 960 kbps）音质正常，真机耳朵验证通过。
- ✅ **确定性测试信号上的 96 kHz bit-exact**：在固定测试信号上，编码器输出与
  华为 so 逐字节完全一致（帧 md5、写位指令流、解码 PCM 三重验证通过）。
- ✅ **核心算法已破解并逐值验证**：频谱对齐、缩放因子公式、band 表选择、
  sign、psy 公式、逐声道位打包等；对 4 组不同信号验证均精确。
- ✅ **全通用配置在基准信号上 bit-exact**：所有信号相关的硬编码表已被算法替代。
- ⏳ **剩余**：华为 gain 循环的联合搜索与 psy 精细 demotion 的逐指令翻译——
  这决定了换信号后帧头 gain/frac/table 字段能否自动匹配华为。
  完成后即可对任意信号 bit-exact，96 kHz 杂音问题即可彻底关闭。

结论：算法层面已基本走通，测试信号上已 bit-exact；最后剩下的是把 gain 决策
从「针对测试信号」推广到「任意信号」的工程对接。

### 如何在安卓上体验

本项目本身只是编码器实现。要在真机上听到它的效果，需要配合我们的
**CodecInjector 蓝牙注入项目**：

🔗 **[github.com/LostMyMind/CodecInjectorL2HC](https://github.com/LostMyMind/CodecInjectorL2HC)**（用 `main` 分支）

它是 [wxxsfxyzm/CodecInjector](https://github.com/wxxsfxyzm/CodecInjector) 的 L2HC 版本 fork
——上游尚未合并 L2HC，所以要用这个 fork 的 `main` 分支，而不是上游仓库。
该项目是一个 LSPosed 模块，把 L2HC 注入安卓蓝牙栈，并支持把编码器 so
替换成洁净室实现来做 A/B 对照。具体装机与重打包步骤见本项目
`docs/cleanroom-playback-test-plan.md`；逐位分析工具见 `tools/unidbg-analysis/`。

### 环境门槛

- **LSPosed / libxposed API 102**（`api-102`，需要对应的 LSPosed 版本）
- **小米 HyperOS 4**（MIUI 蓝牙栈，本项目在其上验证；设备为小米 17 Pro Max，
  Android 17 / API 37）
- 一台已 root、可安装 LSPosed 模块的小米设备，以及一副支持 L2HC 的蓝牙耳机
  （验证用 HUAWEI FreeClip 2）

---

<a id="readme-en"></a>

## English

> 📋 Switching machines: a local `docs/HANDOVER.md` exists (contains plaintext credentials, gitignored, not distributed). On a new machine, obtain easytier/SSH credentials via a secure channel and recreate it.

**An experimental project that replaces the proprietary L2HC encoder in the Android
Bluetooth stack with an MIT-licensed clean-room implementation.**

> ⚠️ **Experimental — not for daily use.** Encoding at 96 kHz currently produces
> noise and is still being fixed; 48 kHz works. Do not ship artifacts from this
> project in a production build.

### Based on

The encoder source comes from **[L2HC-native-linux](https://github.com/darakcheeff/L2HC-native-linux)**
(tag `v1.1.1`, commit `b37485f1`) by darakcheeff, MIT licensed.
On top of it we did Android Bluetooth stack adaptation, bit-exact verification,
and reverse-engineering of the 96 kHz defect. This project is **not** Huawei's
proprietary `libl2hcV2.so` and contains no Huawei proprietary code.

### Why this project

To inject L2HC (vendor codec `0x4c37`) into the Android Bluetooth stack via
LSPosed without depending on the vendor's proprietary encoder `.so`, a legally
redistributable clean-room implementation is needed.

After replacing the encoder on a real device we found: **48 kHz sounds normal,
but 96 kHz at 320 / 640 / 960 kbps all produce noise** (tested on Xiaomi 17 Pro
Max + HUAWEI FreeClip 2). A controlled A/B test confirmed that the same earbuds
and the same link are perfectly fine at 96 kHz with Huawei's original `.so` —
so the noise comes from the clean-room encoder's 960-frame path.

This project reverse-engineers and fixes exactly that: every bit-level decision
of the encoder (spectrum, scale factors, quantization, Huffman table selection,
bit packing, …) is checked against Huawei's ground truth, with the goal of
bit-exact output at 96 kHz as well, eliminating the noise completely.

### Current status

- ✅ **48 kHz**: normal audio at all three bitrates (320 / 640 / 960 kbps), verified by ear on device.
- ✅ **96 kHz bit-exact on a deterministic test signal**: output is byte-for-byte
  identical to Huawei's `.so` (frame md5, bit-write instruction stream, decoded PCM —
  all three verified).
- ✅ **Core algorithms cracked and value-verified**: window alignment, scale factor
  formula, band table selection, sign, psy formula, per-channel bit packing; exact
  across 4 different signals.
- ✅ **Fully general config bit-exact on the reference signal**: all signal-specific
  hard-coded tables replaced by algorithms.
- ⏳ **Remaining**: translating Huawei's joint gain-loop search and the precise psy
  demotion instruction-by-instruction — this decides whether header gain/frac/table
  fields match Huawei automatically for any signal. Once done, arbitrary signals
  will be bit-exact and the 96 kHz noise issue can be closed for good.

Bottom line: the algorithms are largely solved and the test signal is already
bit-exact; what's left is generalizing the gain decision from one test signal to
arbitrary signals.

### Trying it on Android

This project is only the encoder implementation. To hear it on a real device,
use our **CodecInjector** LSPosed injection project:

🔗 **[github.com/LostMyMind/CodecInjectorL2HC](https://github.com/LostMyMind/CodecInjectorL2HC)** (use the `main` branch)

It is an L2HC fork of [wxxsfxyzm/CodecInjector](https://github.com/wxxsfxyzm/CodecInjector) —
the upstream has not merged L2HC yet, so use this fork's `main` branch, not the upstream repo.
It injects L2HC into the Android Bluetooth stack and supports swapping in the
clean-room encoder `.so` for A/B comparison. See
`docs/cleanroom-playback-test-plan.md` for install and repackaging steps; bit-level analysis tools are in `tools/unidbg-analysis/`.

### Requirements

- **LSPosed / libxposed API 102** (a matching LSPosed build)
- **Xiaomi HyperOS 4** (the MIUI Bluetooth stack this was validated on; test device:
  Xiaomi 17 Pro Max, Android 17 / API 37)
- A rooted Xiaomi device able to install LSPosed modules, and an L2HC-capable
  Bluetooth headset (validation used HUAWEI FreeClip 2)
