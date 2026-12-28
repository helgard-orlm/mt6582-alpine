#!/bin/sh
# Drives charge.sh with fake sensors; needs no phone.
cd "$(dirname "$0")" || exit 1
F=$(mktemp -d); mkdir -p $F/battery $F/usb $F/ac; fail=0
echo 1 >$F/usb/online; echo 0 >$F/ac/online; echo 0 >$F/bl; echo 3700 >$F/battery/ISenseVoltage; echo 8014 >$F/battery/TemperatureR
P=$F C=$F/cmd BL=$F/bl LOG=$F/log J=$F/j TICK=0.2 REST=0.1 N=3 sh ./charge.sh & pid=$!
t(){ sleep 1.2; m=$(sed 's/.*mode":"\([a-z]*\).*/\1/' $F/j); c=$(cat $F/cmd)
	if [ "$m" = "$2" ] && [ "$c" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: $m [$c], expected $2 [$3]"; fail=1; fi; }
t "low battery charges" charge "3 0 0"
echo 4100 >$F/battery/TemperatureR; t "45 C stops charging" block "3 1 56"
echo 3100 >$F/battery/TemperatureR; t "55 C returns control to the kernel" hot "3 0 0"
echo 3600 >$F/battery/TemperatureR; t "below 50 C holds again" block "3 1 56"
echo 0 >$F/battery/TemperatureR; t "broken sensor counts as hot" hot "3 0 0"
echo 8014 >$F/battery/TemperatureR; t "sensor back, charging" charge "3 0 0"
echo 3950 >$F/battery/ISenseVoltage; t "full enough stops" block "3 1 56"
echo 0 >$F/usb/online; t "unplugged: normal mode" off "3 0 0"
echo 1 >$F/usb/online; t "plugged in: holds" block "3 1 56"
kill $pid; wait $pid 2>/dev/null; [ "$(cat $F/cmd)" = "3 0 0" ] && echo "ok   exit restores charging" || { echo "FAIL exit"; fail=1; }
exit $fail
