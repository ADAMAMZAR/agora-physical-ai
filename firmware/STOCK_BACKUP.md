# Stock firmware backup (issue #5)

Back up the board before the first flash of our firmware. The backup only reads from the device; nothing is written. The image stays **outside git** (default `~/mosaico-backup/<timestamp>/`).

## 1. Back up

1. Turn the board off and connect a USB-C **data** cable.
2. Put the board in download mode: hold **BOOT**, press **POWER** once, then release BOOT.
3. Find the port. On Windows it shows in Device Manager under "Ports (COM & LPT)".
4. Run:

```powershell
& "$HOME\esp\esp-idf-v6.1\export.ps1"
cd firmware
python scripts/backup_stock.py --port COM5
```

The script does five things:
- Reads the flash ID.
- Dumps the whole flash with `read-flash 0 ALL`. 16 MB takes about 3–5 minutes.
- Checks the dump against the chip with `verify-flash`.
- Saves `espefuse summary`.
- Appends a row to the table below.

The expected board version in `USER_DATA` is `0x0102` (V1.2). `0x0100` (V1.0) uses a different pinout, and the firmware refuses to boot on it.

Copy `~/mosaico-backup/` somewhere safe too, such as a USB stick or cloud drive.

## 2. Restore

**A. Exact image (preferred).** This puts back the very bytes that were dumped, including any installed IDEAs.

```powershell
python -m esptool --chip esp32s31 -p COM5 write-flash 0x0 $HOME\mosaico-backup\<timestamp>\stock_mosaico.bin
```

Before flashing, check the hash against the table below:

```powershell
Get-FileHash -Algorithm SHA256 stock_mosaico.bin
```

**B. Official web flasher.** This gives a clean board but does not restore IDEAs.

1. On the laptop, open **mosaico.ai/en/firmware**.
2. Turn the board off and connect the USB data cable.
3. Hold **BOOT** and press **POWER** once.
4. Click **Connect Device**, choose **Latest Official Firmware**, then click **Start Flashing**.
5. When it finishes, reinstall your IDEAs from Vibe Mode (hold POWER while the board is off).

> Restore test (issue #5): do it once, after our firmware is flashed in #6. Restore with A, confirm the board boots into stock Vibe Mode, then flash ours again.

## Backup record

| Date | MAC | Bytes | SHA-256 | eFuse USER_DATA |
|---|---|---|---|---|
