#!/usr/bin/env python3
"""Deploy the clean-room L2HC encoder to CodecInjector's external SO path.

The external path only works after relabeling the shared object to
system_lib_file; bluetooth_data_file is denied execute by SELinux on
HyperOS. This script never restarts the phone, only the Bluetooth process.
"""

import argparse
import hashlib
import os
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_ADB = Path(r"G:\L2HC\work\tools\android-sdk\platform-tools\adb.exe")
REMOTE_TMP = "/data/local/tmp/libl2hcV2.so"
REMOTE_EXT = "/data/misc/bluetooth/libl2hcV2.so"


def run(cmd, check=True):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if check and p.returncode != 0:
        sys.stderr.write(p.stdout)
        raise SystemExit(f"command failed ({p.returncode}): {' '.join(cmd)}")
    return p


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("so", nargs="?", help="local ARM64 libl2hcV2.so to deploy")
    ap.add_argument("-s", "--serial", default=os.environ.get("ANDROID_SERIAL"), help="adb device serial")
    ap.add_argument("--adb", default=str(DEFAULT_ADB if DEFAULT_ADB.exists() else "adb"))
    ap.add_argument("--remove", action="store_true", help="remove external SO and go back to builtin")
    ap.add_argument("--no-restart", action="store_true", help="do not restart com.android.bluetooth")
    args = ap.parse_args()

    adb = [args.adb]
    if args.serial:
        adb += ["-s", args.serial]

    if args.remove:
        run(adb + ["shell", f"su -c 'rm -f {REMOTE_EXT} {REMOTE_TMP}; killall com.android.bluetooth'"])
        print("removed external SO; Bluetooth restarted with builtin")
        return

    if not args.so:
        ap.error("SO path is required unless --remove is used")
    so = Path(args.so).resolve()
    if not so.is_file():
        raise SystemExit(f"not found: {so}")
    local_md5 = hashlib.md5(so.read_bytes()).hexdigest()
    print(f"local_md5={local_md5} size={so.stat().st_size}")

    run(adb + ["push", str(so), REMOTE_TMP])
    cmd = (
        f"cp {REMOTE_TMP} {REMOTE_EXT} && "
        f"chown bluetooth:bluetooth {REMOTE_EXT} && "
        f"chmod 644 {REMOTE_EXT} && "
        f"chcon u:object_r:system_lib_file:s0 {REMOTE_EXT} && "
        f"rm -f {REMOTE_TMP} && "
        f"md5sum {REMOTE_EXT}"
    )
    out = run(adb + ["shell", f"su -c '{cmd}'"]).stdout.strip()
    print(out)
    if local_md5 not in out:
        raise SystemExit("device md5 mismatch")

    if not args.no_restart:
        run(adb + ["shell", "su -c 'killall com.android.bluetooth'"], check=False)
        time.sleep(6)
        pid = run(adb + ["shell", "pidof com.android.bluetooth"], check=False).stdout.strip()
        print(f"bluetooth_pid={pid}")
        logs = run(adb + ["logcat", "-d", "-v", "time", "-s", "CodecInjector:V"], check=False).stdout
        lines = [x for x in logs.splitlines() if "l2hc_vendor" in x or "dlopen" in x]
        for line in lines[-8:]:
            print(line)


if __name__ == "__main__":
    main()