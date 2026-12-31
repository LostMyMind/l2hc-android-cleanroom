# Clean-room notes

This repository is an independent clean-room implementation of the L2HC encoder
and decoder in pure C. It contains no Huawei proprietary source code and does not
ship or link against Huawei's proprietary `libl2hcV2.so` or other vendor binaries.

## Scope and provenance

- The encoder derives from **[L2HC-native-linux](https://github.com/darakcheeff/L2HC-native-linux)**
  (tag `v1.1.1`, commit `b37485f1`), MIT licensed; see `LICENSE` and `THIRD_PARTY_NOTICES.md`.
- Behavioural alignment was obtained by observing input/output behaviour and
  documented public Bluetooth codec interfaces, and validated against a reference
  encoder on the maintainers' test machine. Reference binaries, captured goldens,
  music test material, device identifiers, and analysis notes are not part of this
  repository. Secrets, local host paths, and device identifiers are kept out of tracked files.
- The decoder in `l2hc-native/unified/src/l2hc_decoder.c`,
  `l2hc_decoder_bridge.c`, `l2hc_decoder_legacy.c`, and `l2hc_decoder_rodata.c`
  is an independent C implementation of the six public `AudioL2hcDec*` ABI entry
  points, based on observed input/output behaviour, ABI/error-code probing, and
  disassembly analysis of the reference binary. It contains no vendor executable
  code, symbols, or reference binaries; `l2hc_decoder_rodata.c` holds only numeric
  codec tables and constants (MDCT windows, QMF/Huffman/residual tables, fixed-point
  thresholds).
- The unified production source tree (`l2hc-native/unified/src/`) contains only
  algorithmic code and standard codec tables. Per-frame reference/oracle tables,
  truth-injection paths, and debug file I/O have been removed; closed experimental
  branches are disabled at build time and production builds define `CLEANROOM_PROD=1`.
- `l2hc-native/unified/build_so.sh` builds the Android arm64 SO from the same
  source and macro set as the host build, exports the five `AudioL2hcEnc*` and six
  `AudioL2hcDec*` ABI symbols through `exports.map`, and enables hardening flags.

## Verification boundary

Bit-exact comparisons against a vendor reference were performed during development
using separate analysis tooling and test material that is intentionally not committed.
The public repository contains host regression scripts (`verify.sh`,
`verify_switch.sh`, `verify_host_matrix.sh`) and the production build script so
that changes can be reproduced and checked by users who supply their own audio
and, when needed, a reference binary.

## Attribution and license

Developed and maintained by **极昼D** on top of the MIT-licensed
upstream work above. All modifications in this repository are released under the
MIT license in `LICENSE`.
