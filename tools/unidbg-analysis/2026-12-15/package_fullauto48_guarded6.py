#!/usr/bin/env python3
"""Package fullauto + 48k macro-pollution guards into a signed debug APK."""
import os, subprocess, zipfile, hashlib
ROOT = r"G:/CodecInjector"
CLEANROOM = r"G:/l2hc-android-cleanroom"
BASE = os.path.join(ROOT, "app/build/outputs/apk/debug/app-debug.apk")
OUT = os.path.join(ROOT, "app/build/outputs/apk/debug")
SO = os.path.join(CLEANROOM, ".cache/analysis/libl2hc_fullauto48_guarded6.so")
ENTRY = "lib/arm64-v8a/libl2hcV2.so"
JAVA = r"G:/L2HC/work/tools/jdk21/jdk-21.0.13.1+2/bin/java.exe"
APKSIGNER = r"G:/L2HC/work/tools/android-sdk/build-tools/35.0.0/lib/apksigner.jar"
ZIPALIGN = r"G:/L2HC/work/tools/android-sdk/build-tools/35.0.0/zipalign.exe"
KS_PROPS = os.path.join(ROOT, "keystore.properties")
props = {}
for line in open(KS_PROPS, encoding="utf-8"):
    if "=" in line:
        k, v = line.strip().split("=", 1)
        props[k] = v
ks = os.path.join(ROOT, props["storeFile"])

def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for c in iter(lambda: f.read(1 << 20), b""):
            h.update(c)
    return h.hexdigest()

raw = os.path.join(OUT, "app-l2hc-fullauto48-guarded6-raw.apk")
aligned = os.path.join(OUT, "app-l2hc-fullauto48-guarded6-aligned.apk")
signed = os.path.join(OUT, "app-l2hc-fullauto48-guarded6.apk")
with open(SO, "rb") as f:
    so = f.read()
with zipfile.ZipFile(BASE) as zi, zipfile.ZipFile(raw, "w", zipfile.ZIP_DEFLATED) as zo:
    for info in zi.infolist():
        zo.writestr(info, so if info.filename == ENTRY else zi.read(info.filename))
subprocess.run([ZIPALIGN, "-f", "-p", "4", raw, aligned], check=True)
subprocess.run([JAVA, "-jar", APKSIGNER, "sign", "--ks", ks,
    "--ks-key-alias", props["keyAlias"], "--ks-pass", "pass:" + props["storePassword"],
    "--key-pass", "pass:" + props["keyPassword"], "--v1-signing-enabled", "true",
    "--v2-signing-enabled", "true", "--v3-signing-enabled", "true",
    "--out", signed, aligned], check=True)
v = subprocess.run([JAVA, "-jar", APKSIGNER, "verify", "--verbose", "--min-sdk-version", "37", signed],
                   text=True, capture_output=True)
ok = "Verifies" in v.stdout or v.returncode == 0
print("APK=%s" % signed)
print("APK_MD5=%s" % md5(signed))
print("SO_MD5=%s" % md5(SO))
print("VERIFY=%s" % ok)
if not ok:
    print(v.stdout[-1500:])
    print(v.stderr[-1500:])
    raise SystemExit(2)
