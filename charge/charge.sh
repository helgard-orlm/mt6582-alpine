#!/bin/sh
# Keeps an always-plugged-in phone battery between two voltages instead of at 100 %.
#
# This kernel has no "do not charge" switch, so the script feeds the charger driver a fake battery
# temperature of 56 C through /proc/mtk_battery_cmd/battery_cmd. Driver limits: stop at 55, resume
# below 50, power off at 60. The fake value also hides real overheating from the driver, so the
# script reads the thermistor itself and gives control back to the kernel at 55 C.
# Exit or reboot restores normal charging. The percentage is wrong while charging is held: use mV.
LOW=${LOW:-3750} HIGH=${HIGH:-3900}          # mV with the charger paused
BL_MV=${BL_MV:-150}                          # voltage sag at full backlight, added back
P=${P:-/sys/class/power_supply}; C=${C:-/proc/mtk_battery_cmd/battery_cmd}
BL=${BL:-/sys/class/leds/lcd-backlight/brightness}; LOG=${LOG:-/var/log/charge.log}; J=${J:-/run/charge.json}
TICK=${TICK:-20} REST=${REST:-45} N=${N:-30} # poll period, pause before a reading, polls between readings
allow(){ echo "3 0 0" >$C; }
block(){ echo "3 1 56" >$C; }
v(){ echo $(( $(cat $P/battery/ISenseVoltage) + $(cat $BL)*BL_MV/255 )); }
log(){ echo "$(date '+%F %T') $*" >>$LOG; }
out(){ echo "{\"mode\":\"$M\",\"mv\":$V,\"usb\":$U,\"temp\":$T,\"ts\":$(date +%s)}" >$J.n && mv $J.n $J; }
# Real temperature: 10k NTC in parallel with 27k, table from the kernel, -20..60 C in steps of 5.
# A missing or absurd reading counts as overheating.
temp(){
	r=$(cat $P/battery/TemperatureR 2>/dev/null)
	[ "${r:-0}" -gt 0 ] && [ "$r" -lt 26900 ] || { echo 99; return; }
	r=$((27000*r/(27000-r))); t=-20; p=
	for x in 69709 54633 43155 34343 27523 22206 18031 14730 12103 10000 8306 6935 5818 4904 4152 3531 3016; do
		[ $r -ge $x ] && { [ -n "$p" ] && echo $((t-5+5*(p-r)/(p-x))) || echo -20; return; }
		p=$x; t=$((t+5))
	done
	echo 60
}
trap allow EXIT; trap 'exit 0' TERM INT HUP
M=block; block; sleep $REST; V=$(v); U=1; n=0; T=$(temp); log "start $V mV, range $LOW-$HIGH"
while :; do
	U=$(cat $P/usb/online); [ "$(cat $P/ac/online)" = 1 ] && U=1
	T=$(temp)
	if [ "$T" -ge 55 ] && [ "$M" != hot ]; then M=hot; allow; V=$(v); log "HOT $T C: control returned to the kernel"
	elif [ "$M" = hot ]; then V=$(v); [ "$T" -lt 50 ] && { M=block; block; log "cooled to $T C"; }
	elif [ "$M" = charge ] && [ "$T" -ge 45 ]; then M=block; block; log "charging stopped at $T C"
	elif [ "$U" = 0 ]; then
		[ "$M" = off ] || { M=off; allow; log "power lost, $(v) mV"; }
		V=$(v)
	elif [ "$M" = off ]; then M=block; block; sleep $REST; V=$(v); log "power back, $V mV"
	elif [ "$M" = block ]; then V=$(v); [ "$V" -lt "$LOW" ] && [ "$T" -lt 40 ] && { M=charge; allow; n=0; log "charging from $V mV"; }
	else
		n=$((n+1))
		if [ $n -ge $N ]; then
			n=0; block; sleep $REST; V=$(v)
			if [ "$V" -ge "$HIGH" ]; then M=block; log "stopped at $V mV"; else allow; fi
		fi
	fi
	out; sleep $TICK
done
