#!/bin/bash
# T=<instance> t.sh start [cycles] [cmd] | shot name | k keys... | type text | stop ; each instance has its own display, C: drive, config
T=${T:-1}; export DISPLAY=:$((20+T)); W=/tmp/w$T; mkdir -p $W/c $W/cap
case $1 in
start) [ -f $W/pid ] && kill $(cat $W/pid) 2>/dev/null; [ -f $W/xpid ] && kill -0 $(cat $W/xpid) 2>/dev/null || { Xvfb $DISPLAY -screen 0 1600x900x24 >/dev/null 2>&1 & echo $! >$W/xpid; sleep 1; }
 cp "$(dirname "$0")/LANTERN.EXE" $W/c/
 printf '[dosbox]\ncaptures=%s/cap\n[cpu]\ncycles=%s\n[autoexec]\nmount c %s/c\nc:\n%s\n' $W "${2:-auto}" $W "${3:-LANTERN}" > $W/conf
 SDL_AUDIODRIVER=${AD:-dummy} SDL_DISKAUDIOFILE=$W/a.raw ${DB:-dosbox} -conf $W/conf >$W/log 2>&1 & echo $! >$W/pid; date +%s.%N > $W/t0; sleep ${WAIT:-3.5};;
shot) import -window $(xdotool search --name DOSBox | tail -1) $W/$2.png;;
k) shift; for a in "$@"; do xdotool key --delay 50 $a; sleep 0.12; done;;
type) xdotool type --delay 50 "$2";;
mouse) xdotool $2;;
stop) kill $(cat $W/pid) $(cat $W/xpid); rm -f $W/pid $W/xpid;;
esac
