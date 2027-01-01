# Unified L2HC encoder/decoder (single binary, runtime rate dispatch)

本目录是 **L2HC 编解码器的唯一正式交付源码树**。一份 C 源码 + 一组来自 `build.sh`
的编译宏，可以生成 host 回归二进制和 Android arm64 生产 SO；编码器由
`AudioL2hcEncSetParam` 传入的采样率、帧长与码率动态选择路径，解码器通过六个
`AudioL2hcDec*` ABI 提供与华为原厂对齐的解码能力。

## 状态

已在 28 组主矩阵（44.1 / 48 / 88.2 / 96 kHz × 96 / 128 / 144 / 256 / 320 / 640 / 960 kbps，
真实音乐 + 38 步播放状态机，共 2470 帧）及额外/奇数码率抽样中，与华为原厂编码器
逐帧逐字节对拍全部为 0 差。所有决策由洁净室实现自行计算，不依赖逐帧真值表或厂商 SO；
逆向期 oracle 表、注入块、逐帧调试文件和未启用的实验分支已移除。

解码器部分已补齐 `AudioL2hcDecGetSize` / `AudioL2hcDecInit` / `AudioL2hcDecSetParam` /
`AudioL2hcDecApply` / `AudioL2hcDecGetParam` / `AudioL2hcDecGetVersion` 六个 ABI；默认参数、错误码、对齐校验、帧头
校验、帧后 `GetParam`、`out_bytes` 与 96 字节版本块行为按原厂 ABI 实现。解码覆盖四种算法（algo 0/1/2/3）、
44.1 / 48 / 88.2 / 96 kHz、单/双声道、16/24/32-bit 输出及 96 kHz 高成本双单声道子流；在原厂对拍套件的
全量 API 向量与 128 组帧头/格式/算法连续切换序列上逐字节输出一致（`diffBytes=0`）。

支持范围：

- 编码：44.1 kHz / N=480、48 kHz / N=480、88.2 kHz / N=960、96 kHz / N=960；
- 96 / 128 / 144 / 256 / 320 / 640 / 960 kbps 主档位，以及 160 / 192 / 224 / 288 /
  384 / 480 / 512 / 768 / 896 与 97 / 129 / 191 / 255 / 299 / 321 / 641 / 961 等抽样档位；
- 同一编码器实例可在不同码率间切换，切换段输出与独立编码同一段一致；
- 解码：44.1 / 48 / 88.2 / 96 kHz，N=480 / 960，单/双声道，16/24/32-bit PCM 输出，
  以及 96 kHz 高成本（双单声道子流）路径。

## 构建

依赖：`bash`、`gcc`（host）、Android NDK r30（或包含 clang/lld 的较新 NDK）、`python3`（仅部分验证脚本）。

```bash
# 1) host 回归二进制（产出 gen_frame_unified）
bash build.sh

# 2) arm64 Android 生产 SO（产出 libl2hc_unified.so）
#    推荐通过 NDK 根目录或环境变量指定工具链，不写死机器路径：
ANDROID_NDK_HOME=/path/to/android-ndk bash build_so.sh
# 或
NDK_CLANG=/path/to/ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/clang bash build_so.sh
```

`build_so.sh` 与 `build.sh` 使用同一组 `-D` 宏，并额外启用：

- `-ffp-contract=off -fno-strict-aliasing -O2 -fPIC`
- `-fstack-protector-strong -D_FORTIFY_SOURCE=2`
- `-Wl,--pack-dyn-relocs=android -Wl,--no-undefined -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack`
- `exports.map`：导出 `AudioL2hcEnc*` 与 `AudioL2hcDec*` 共十二个 ABI 符号
  （GetSize / Init / SetParam / Apply / GetParam / GetVersion），隐藏内部实现和全局变量；
  同时以 `-Wl,-s` 去除调试符号。

生产构建包含 `-DCLEANROOM_PROD=1`，所有调试文件写入与追踪代码在编译期禁用；
生成的 SO 只依赖 Android libc/libm，不引用 `fopen`/`fprintf`/`stderr` 等调试 I/O。

## 回归验证

```bash
# 固定 golden PCM 的 host bit-exact 回归（需要分析机的 golden 素材；23 项，含历史 144/48/44.1/88.2k 项）
bash verify.sh ./gen_frame_unified /path/to/pcm_dir

# 同实例码率切换（144<->320）回归
bash verify_switch.sh ./build.sh /path/to/t1.pcm

# 两份 host 二进制的 28 组音乐矩阵差分回归（推荐用于每次改源码后对比修改前后）
bash verify_host_matrix.sh ./gen_frame_unified_before ./gen_frame_unified /path/to/music_pcm_dir
```

`verify.sh` 中的历史路径与 md5 仅作为分析机回归基线；真实音乐 28 组状态机矩阵的
逐帧对拍由分析机上的 unidbg PlaybackTest 完成（本仓库不附带版权音乐素材或厂商 SO）。
修改源码后至少应通过 `verify.sh`、`verify_switch.sh` 和 `verify_host_matrix.sh`。

## 与仓库其他目录的关系

- `l2hc-native/src/`：保留的历史主线源码，独立构建的红线不受本目录影响；
- `l2hc-native/rate144/`：保留的历史 144k 源码快照；
- `l2hc-native/unified/`：正式交付源码树（本目录）。

- `l2hc-native/unified/src/`：正式交付源码树（本目录）；解码器由 `l2hc_decoder.c`（算法 1 及 ABI）、
  `l2hc_decoder_bridge.c`（帧桥接）、`l2hc_decoder_legacy.c`（算法 0/2/3）和 `l2hc_decoder_rodata.c`
  （编解码数值常量表）组成。

本项目为独立洁净室实现，MIT 许可，不含华为专有代码；开发署名：**极昼D**。
