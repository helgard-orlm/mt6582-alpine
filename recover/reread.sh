#!/bin/sh
# Runs on the device. Reads a file N times past the page cache and writes all copies to stdout.
#   ssh phone sh -s /mnt/system/etc/firmware/WIFI_RAM_CODE_MT6582 100 < reread.sh > reads.bin
i=0
while [ $i -lt "${2:-100}" ]; do
	echo 3 >/proc/sys/vm/drop_caches
	cat "$1" || exit 1
	i=$((i+1))
done
