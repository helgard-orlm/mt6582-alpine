# Alpine Linux on MT6582 phones with the stock 3.4 kernel, WiFi included

Turns an old MediaTek MT6582 phone into a small Linux box: Alpine from a microSD card, SSH over WiFi, no Android running and no kernel to build. The stock vendor kernel stays, because it already contains the drivers.

Developed on a **Fly IQ4414 Quad** (kernel 3.4.67, 1 GB RAM). Other MT6582 devices with a KitKat-era vendor kernel are close relatives, but offsets, firmware names and sensors can differ.

| Folder | What it gives you |
|---|---|
| [`wifi/`](wifi) | `wmtup`, one static program that replaces Android's `wmt_loader` and `6620_launcher` |
| [`boot/`](boot) | boot image packer and init scripts for a microSD root |
| [`recover/`](recover) | get a good copy of a file from flash that returns different data on every read |
| [`charge/`](charge) | keep an always-plugged-in battery between two voltages instead of at 100 % |

## Before you start

- Dump the whole eMMC first, for example with [mtkclient](https://github.com/bkerler/mtkclient), and keep the dump private: it holds the IMEI, radio calibration and personal data.
- Never overwrite the preloader.
- Check that the battery is not swollen.
- No firmware is included here. It belongs to its vendors; take it from your own device.

## WiFi

Check that the driver is built in: `/dev/wmtdetect` exists. A dangling `/system/lib/modules/wlan.ko` link is normal in that case.

**Build** for ARMv7, on the phone (`apk add gcc musl-dev linux-headers`) or with any static cross compiler:

```sh
gcc -O2 -static -o wmtup wifi/wmtup.c
```

**Copy** from your own partitions, mounted read-only (`mount -o ro,noload`):

| From | To |
|---|---|
| `/system/etc/firmware/WIFI_RAM_CODE_MT6582`, `WMT_SOC.cfg`, `mt6572_82_patch_e1_*_hdr.bin` | `/etc/firmware/` |
| `/data/nvram/APCFG/APRDEB/WIFI` (your MAC address and calibration) | the same path |

The kernel opens the config by its Android path, so add a link: `mkdir -p /system/etc && ln -s /etc/firmware /system/etc/firmware`.

**Run:**

```sh
wmtup &                      # keep it running
echo 1 > /dev/wmtWifi        # wlan0 appears
```

`wpa_supplicant -D nl80211` and `udhcpc` work as usual. `wifi/wifi.start` does all of it at boot: install it as `/etc/local.d/wifi.start` and put your network into `/etc/wpa_supplicant/wpa_supplicant.conf`.

Expect modest speed: about 8 Mbit/s was measured next to the router. Bluetooth, GPS and FM device nodes appear too, but have not been tried.

## Booting from microSD

1. Format the first partition with features kernel 3.4 understands: `mke2fs -t ext4 -O ^metadata_csum,^64bit,^orphan_file /dev/sdX1`
2. Unpack the Alpine **armv7** minirootfs, install `dropbear` (plus `wpa_supplicant` and `iw` for WiFi), put your key into `/root/.ssh/authorized_keys`, and copy `boot/phone-init` to `/sbin/phone-init`.
3. Pack the image, using your stock boot or recovery image and a static armv7 busybox:

   ```sh
   boot/mkboot.py --stock stock_boot.img --busybox busybox.static --init boot/init --out boot_linux.img
   ```
4. Write it to the boot partition, read it back and compare.

Over USB the phone is `172.16.42.1`; give your computer `172.16.42.2/24`. Without a card you get a rescue shell with `nc 172.16.42.1 23`. It has no password.

Two traps: `/proc/dumchar_info` offsets may be relative to a base inside the eMMC (8 MiB here), and with a cable connected the phone turns itself back on after `poweroff`.

## Files from decaying flash

Phones that sat unpowered for years can return different bytes on every read. If a file carries a checksum, one correct read is enough, and you can prove it is correct:

```sh
ssh phone sh -s /mnt/system/etc/firmware/WIFI_RAM_CODE_MT6582 100 < recover/reread.sh > reads.bin
recover/pick.py reads.bin 160368 WIFI_RAM_CODE_MT6582 --check wifi     # size in bytes
```

The WiFi RAM code stores a CRC32 at offset 4 covering everything from offset 8. `--check gzip` suits kernels. Without a checksum the script takes the majority copy and says that it is not proven. In a really weak block the majority is often wrong.

## Battery

`charge/charge.sh` pauses charging around 3.90 V and resumes below 3.75 V.

**Read this first.** The driver has no switch for it, so the script reports a fake battery temperature of 56 °C. That also disables the driver's own overheating shutdown while charging is paused. The script therefore reads the thermistor itself, stops charging at 45 °C and returns control to the kernel at 55 °C or if the sensor fails. The limits (55/50/60 °C) and the thermistor table come from this phone's kernel. **Check yours before using it.** `charge/test.sh` runs the logic against fake sensors.

## Status

- Works on the phone, including after reboots: `wmtup`, WiFi autostart, boot from microSD, pausing and resuming charge.
- The init scripts here are simplified from the ones running on the phone, and this exact version has not been booted. The packer reproduces the kernel part of the working image byte for byte.
- Overheating protection has been tested with simulated readings only, and a full charge cycle has not been observed yet.

## Related projects

- [mt6582-linux](https://github.com/moh-sarwat/mt6582-linux): Alpine on MT6582/MT8382 tablets, with display, touch and X11 notes. A good starting point for the screen.
- [openmttools](https://github.com/lscorcia/openmttools), [wmt-pyloader](https://github.com/Muzuwi/wmt-pyloader), [onyx-linux](https://github.com/frost-1256/onyx-linux): the same kind of WiFi bring-up for other MediaTek chips.
- [zh960-mainline-linux](https://github.com/dolbaras/zh960-mainline-linux): mainline Linux on an MT6582 tablet.

## License

MIT
