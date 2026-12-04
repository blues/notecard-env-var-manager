#!/usr/bin/env python3
"""Build, flash and run the hardware tests on a Swan + Notecard.

See README.md in this directory for the setup this needs.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

import serial

HW_DIR = Path(__file__).resolve().parent
REPO_DIR = HW_DIR.parents[1]
BUILD_DIR = REPO_DIR / "build" / "hw"
DEPS_DIR = BUILD_DIR / "deps"

TARGETS = ["arduino", "zephyr_note_c", "note_zephyr", "bare_metal"]
NOTE_ZEPHYR_TAG = "v1.3.4"
NOTE_C_TAG = "v2.6.2"
SWAN_FQBN = "STMicroelectronics:stm32:Blues:pnum=SWAN_R5"
CLOUD_VAR = "nevm_hwt_cloud"
NOTEHUB_API = "https://api.notefile.net/v1"
RUN_TIMEOUT_S = 20 * 60
DEFAULT_PROGRAMMER = ("/Applications/STMicroelectronics/STM32Cube/STM32CubeProgrammer/"
                      "STM32CubeProgrammer.app/Contents/Resources/bin/STM32_Programmer_CLI")


def run(cmd, **kwargs):
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    subprocess.run(cmd, check=True, **kwargs)


def clone(url, tag, dest):
    if dest.exists():
        return
    run(["git", "-c", "advice.detachedHead=false", "clone", "--quiet", "--depth", "1",
         "--branch", tag, "--recurse-submodules", "--shallow-submodules", url, dest])


def build(target, args):
    out = BUILD_DIR / target
    if target == "arduino":
        run(["arduino-cli", "compile", "-b", SWAN_FQBN, "--warnings", "all",
             "--library", REPO_DIR, "--library", HW_DIR / "common",
             "--build-path", out, HW_DIR / "arduino"])
        return out / "arduino.ino.hex"

    if target in ("zephyr_note_c", "note_zephyr"):
        extra = []
        if target == "zephyr_note_c":
            run(["git", "submodule", "update", "--init",
                 "non_arduino_examples/zephyr/note-c",
                 "non_arduino_examples/zephyr/note-zephyr"], cwd=REPO_DIR)
        else:
            clone("https://github.com/blues/note-zephyr", NOTE_ZEPHYR_TAG,
                  DEPS_DIR / "note-zephyr")
            extra = ["--", "-DEXTRA_ZEPHYR_MODULES=/host-volume/build/hw/deps/note-zephyr"]
        run(["docker", "run", "--rm", "--user", "blues", "-v", f"{REPO_DIR}:/host-volume",
             args.zephyr_image, "build", "-b", "swan_r5", "-p", "always",
             "-d", f"/host-volume/build/hw/{target}",
             f"/host-volume/test/hardware/{target}", *extra])
        return out / "zephyr" / "zephyr.hex"

    clone("https://github.com/blues/note-c", NOTE_C_TAG, DEPS_DIR / "note-c")
    run(["make", "-B", "-C", HW_DIR / "bare_metal", f"NOTE_C_DIR={DEPS_DIR / 'note-c'}",
         f"BUILD_DIR={out}"])
    return out / "nevm_hw_test.hex"


def flash(programmer, image):
    run([programmer, "-c", "port=SWD", "mode=UR", "-e", "all", "-w", image, "-v", "-rst"],
        stdout=subprocess.DEVNULL)


def notehub(method, path, token, body=None):
    req = urllib.request.Request(
        NOTEHUB_API + path, method=method,
        data=None if body is None else json.dumps(body).encode(),
        headers={"Authorization": f"Bearer {token}", "Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=30) as rsp:
        data = rsp.read()
    return json.loads(data) if data else None


def env_path(device):
    return f"/projects/{device['product']}/devices/{device['device']}/environment_variables"


def set_cloud_var(token, device, value):
    # Remember the device's own value, if any, before the first write so it can
    # be put back at the end.
    if "prior" not in device:
        current = notehub("GET", env_path(device), token) or {}
        device["prior"] = (current.get("environment_variables") or {}).get(CLOUD_VAR)
    notehub("PUT", env_path(device), token, {"environment_variables": {CLOUD_VAR: value}})
    device["wrote"] = True


def restore_cloud_var(token, device):
    if not device.get("wrote"):
        return
    if device.get("prior") is not None:
        notehub("PUT", env_path(device), token,
                {"environment_variables": {CLOUD_VAR: device["prior"]}})
    else:
        notehub("DELETE", f"{env_path(device)}/{CLOUD_VAR}", token)


def run_target(target, port, image, args, token, device):
    with serial.Serial(port, 115200, timeout=1) as ser:
        ser.reset_input_buffer()
        flash(args.programmer, image)
        deadline = time.monotonic() + RUN_TIMEOUT_S
        buf = b""
        while time.monotonic() < deadline:
            buf += ser.read(512)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").rstrip("\r")
                print(f"[{target}] {line}", flush=True)

                if line.startswith("INFO hub.get "):
                    try:
                        info = json.loads(line[len("INFO hub.get "):])
                        device.update(product=info.get("product"), device=info.get("device"))
                    except ValueError:
                        pass
                elif line.startswith("HOST_ACTION"):
                    value = f"{target}-{int(time.time())}"
                    if token and device.get("product"):
                        set_cloud_var(token, device, value)
                        print(f"[{target}] (set {CLOUD_VAR}={value} in Notehub)", flush=True)
                    else:
                        print(f"[{target}] Set the device environment variable {CLOUD_VAR} "
                              f"in Notehub to a new value, e.g. \"{value}\".", flush=True)
                else:
                    m = re.match(r"RESULT .* pass=(\d+) fail=(\d+)", line)
                    if m:
                        return int(m.group(1)), int(m.group(2))
    print(f"[{target}] timed out without a RESULT line", flush=True)
    return 0, 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True,
                        help="the STLINK-V3MINI virtual COM port, e.g. /dev/cu.usbmodem1234")
    parser.add_argument("--targets", default=",".join(TARGETS),
                        help=f"comma-separated subset of {','.join(TARGETS)}")
    parser.add_argument("--zephyr-image", default="nevm-zephyr-west",
                        help="Docker image built from non_arduino_examples/zephyr/Dockerfile")
    parser.add_argument("--programmer",
                        default=shutil.which("STM32_Programmer_CLI") or DEFAULT_PROGRAMMER,
                        help="path to STM32_Programmer_CLI")
    args = parser.parse_args()

    targets = [t for t in args.targets.split(",") if t]
    unknown = set(targets) - set(TARGETS)
    if unknown:
        parser.error(f"unknown targets: {', '.join(sorted(unknown))}")

    token = os.environ.get("NOTEHUB_TOKEN")
    device = {}
    results = {}
    try:
        for target in targets:
            image = build(target, args)
            results[target] = run_target(target, args.port, image, args, token, device)
    finally:
        if token:
            restore_cloud_var(token, device)

    print("\nSummary:")
    for target, (passed, failed) in results.items():
        print(f"  {target:14} pass={passed} fail={failed}")
    sys.exit(0 if results and all(f == 0 for _, f in results.values()) else 1)


if __name__ == "__main__":
    main()
