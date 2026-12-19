#!/usr/bin/env python3
# Copyright 2026 XMOS LIMITED.
# This Software is subject to the terms of the XMOS Public Licence: Version 1.
"""
Create the flash data partition image which holds the WF200 firmware, and
optionally write it to the board together with an application using xflash.

The image is the magic bytes "WFX0", the firmware length as a little-endian
32-bit word, then the firmware (wfm_wf200_C0.sec). lib_wifi reads it from the
start of the data partition (see WIFI_WF200_FW_OFFSET in wifi.h).

The WF200 firmware is distributed by Silicon Labs under the Silicon Labs
Master Software License Agreement; see third_party/wfx-firmware/LICENSE.md.

Examples:
    # Create the image only
    python3 tools/wf200_flash_image.py

    # Create the image and write it to flash with an application
    python3 tools/wf200_flash_image.py --xe examples/app_wifi_xk_evk_xu316/bin/app_wifi_xk_evk_xu316.xe
"""

import argparse
import pathlib
import struct
import subprocess
import sys

MAGIC = b"WFX0"
REPO_DIR = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_FIRMWARE = REPO_DIR / "third_party" / "wfx-firmware" / "wfm_wf200_C0.sec"
DEFAULT_OUTPUT = pathlib.Path("wf200_firmware.wf200.bin")
DEFAULT_BOOT_PARTITION_SIZE = "0x100000"


def build_image(firmware: pathlib.Path, output: pathlib.Path) -> None:
    data = firmware.read_bytes()
    if len(data) == 0:
        sys.exit(f"error: {firmware} is empty")
    output.write_bytes(MAGIC + struct.pack("<I", len(data)) + data)
    print(f"Wrote {output} ({len(data)} bytes of firmware from {firmware})")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--firmware", type=pathlib.Path, default=DEFAULT_FIRMWARE,
                        help="WF200 firmware file (default: %(default)s)")
    parser.add_argument("--output", type=pathlib.Path, default=DEFAULT_OUTPUT,
                        help="data partition image to create (default: %(default)s)")
    parser.add_argument("--xe", type=pathlib.Path,
                        help="application to write to flash with the image, using xflash")
    parser.add_argument("--adapter-id",
                        help="xTAG adapter ID, if more than one is connected (see xrun -l)")
    parser.add_argument("--boot-partition-size", default=DEFAULT_BOOT_PARTITION_SIZE,
                        help="size of the flash boot partition (default: %(default)s)")
    args = parser.parse_args()

    if not args.firmware.is_file():
        sys.exit(f"error: {args.firmware} not found. "
                 "Run \"git submodule update --init\" in the lib_wifi repository.")

    build_image(args.firmware, args.output)

    if args.xe is not None:
        if not args.xe.is_file():
            sys.exit(f"error: {args.xe} not found")
        # The application comes before --data: --data takes an optional flash
        # name before the file, so a following argument would be misread.
        cmd = ["xflash", "--boot-partition-size", args.boot_partition_size,
               str(args.xe), "--data", str(args.output)]
        if args.adapter_id:
            cmd[1:1] = ["--adapter-id", args.adapter_id]
        print("Running:", " ".join(cmd))
        subprocess.run(cmd, check=True)


if __name__ == "__main__":
    main()
