"""Plan B step 3.1: replace the bundled encoder .so in the release APK.

Only lib/arm64-v8a/libl2hcV2.so changes. Every other zip entry (name, CRC,
compress_type, date_time) is verified byte-for-byte against the original.
APK signing block / META-INF signatures are dropped by rewriting the zip;
apksigner re-signs afterwards with the same key.
"""
import hashlib
import sys
import zipfile
import zlib

ORIG = r"G:/CodecInjector/app/build/outputs/apk/release/app-release.apk"
# §8 revision: 5-symbol shim build, verified bitstream-identical by bitmatch.
CLEAN = r"G:/CodecInjector/.cache/cleanroom-playback/libl2hc_clean5.so"
OUT = r"G:/CodecInjector/.cache/cleanroom-playback/experiment2-unsigned.apk"
TARGET = "lib/arm64-v8a/libl2hcV2.so"

clean = open(CLEAN, "rb").read()
with zipfile.ZipFile(ORIG, "r") as src:
    infos = src.infolist()
    with zipfile.ZipFile(OUT, "w") as dst:
        for info in infos:
            data = clean if info.filename == TARGET else src.read(info)
            # New ZipInfo copy so we don't mutate the source's infolist.
            ni = zipfile.ZipInfo(info.filename, info.date_time)
            ni.compress_type = info.compress_type
            ni.comment = info.comment
            ni.extra = info.extra
            ni.create_system = info.create_system
            ni.create_version = info.create_version
            ni.extract_version = info.extract_version
            ni.external_attr = info.external_attr
            ni.internal_attr = info.internal_attr
            ni.flag_bits = info.flag_bits & ~0x08  # no data descriptor
            dst.writestr(ni, data)
        dst.comment = src.comment

with zipfile.ZipFile(ORIG) as a, zipfile.ZipFile(OUT) as b:
    ai, bi = a.infolist(), b.infolist()
    assert [x.filename for x in ai] == [x.filename for x in bi], "entry list changed"
    diffs = []
    for x, y in zip(ai, bi):
        same = (x.CRC == y.CRC and x.file_size == y.file_size
                and x.compress_type == y.compress_type and x.date_time == y.date_time)
        if not same:
            diffs.append(x.filename)
        print(f"{'SAME' if same else 'DIFF'}  {x.filename:55s} "
              f"size={x.file_size:8d}->{y.file_size:8d} crc={x.CRC:08x}->{y.CRC:08x}")
    assert diffs == [TARGET], f"unexpected changed entries: {diffs}"
    assert b.getinfo(TARGET).compress_type == 0, "so must stay stored"
    assert hashlib.md5(b.read(TARGET)).hexdigest() == hashlib.md5(clean).hexdigest()
    print("SELF-CHECK OK: only", TARGET, "changed; stored/uncompressed preserved")
    print("clean so md5", hashlib.md5(clean).hexdigest(), "crc", hex(zlib.crc32(clean)))
