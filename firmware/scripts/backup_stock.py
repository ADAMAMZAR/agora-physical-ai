#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Back up the ESP-Mosaico stock firmware and eFuse summary (issue #5).

Run inside an activated ESP-IDF v6.1 shell, with the board in download mode
(power off, hold BOOT, press POWER, release BOOT):

    python scripts/backup_stock.py --port COM5

Read-only: nothing is written to the device. The image is stored OUTSIDE the
repo (default ~/mosaico-backup) and its SHA-256 is appended to STOCK_BACKUP.md.
"""
import argparse
import datetime
import hashlib
import pathlib
import subprocess
import sys

CHIP = "esp32s31"
HERE = pathlib.Path(__file__).resolve().parent
RECORD = HERE.parent / "STOCK_BACKUP.md"


def run(cmd, log):
    print("+", " ".join(cmd), flush=True)
    out = subprocess.run(cmd, capture_output=True, text=True)
    log.write_text(out.stdout + out.stderr, encoding="utf-8")
    if out.returncode:
        sys.exit(f"FAILED ({out.returncode}): see {log}")
    return out.stdout


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="serial port, e.g. COM5 or /dev/ttyACM0")
    ap.add_argument("--out-dir", default=str(pathlib.Path.home() / "mosaico-backup"))
    a = ap.parse_args()

    out = pathlib.Path(a.out_dir) / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    out.mkdir(parents=True)
    if HERE.parent.parent in out.resolve().parents:
        sys.exit("Refusing to store the backup inside the git repo; pick --out-dir elsewhere.")

    esptool = [sys.executable, "-m", "esptool", "--chip", CHIP, "-p", a.port]
    espefuse = [sys.executable, "-m", "espefuse", "--chip", CHIP, "-p", a.port]
    image = out / "stock_mosaico.bin"

    flash_id = run(esptool + ["flash-id"], out / "flash_id.txt")
    run(esptool + ["read-flash", "0", "ALL", str(image)], out / "read_flash.txt")
    # On-chip MD5 compare: proves the dump matches the flash without a second full read.
    run(esptool + ["verify-flash", "0x0", str(image)], out / "verify_flash.txt")
    efuse = run(espefuse + ["summary"], out / "efuse_summary.txt")

    digest = sha256(image)
    size = image.stat().st_size
    (out / "stock_mosaico.bin.sha256").write_text(f"{digest}  stock_mosaico.bin\n")
    user_data = [l.strip() for l in efuse.splitlines() if "USER_DATA" in l.upper()]
    mac = next((l.split()[-1] for l in flash_id.splitlines() if l.startswith("MAC")), "?")

    with open(RECORD, "a", encoding="utf-8") as f:
        f.write(f"| {datetime.date.today()} | `{mac}` | {size} | `{digest}` | "
                f"{'; '.join(user_data) or 'see efuse_summary.txt'} |\n")

    print(f"\nOK  {image}  ({size} bytes)\nSHA-256 {digest}\nRecorded in {RECORD}")
    if size != 16 * 1024 * 1024:
        print(f"WARNING: expected 16 MB, got {size} bytes. Check flash_id.txt.")


if __name__ == "__main__":
    main()
