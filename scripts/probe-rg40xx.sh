#!/usr/bin/env bash
set -euo pipefail
ssh -o ConnectTimeout=5 "${RG40XX_USER:-root}@${RG40XX_HOST:-192.168.178.76}" '
uname -a
cat /etc/os-release
cat /proc/cpuinfo
cat /proc/meminfo | head -5
ls -l /usr/lib/libSDL2-2.0.so.0 /usr/lib/libEGL.so.1 /usr/lib/libGLESv2.so.2
cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq
cat /sys/class/thermal/thermal_zone0/temp
cat /proc/asound/cards
'
