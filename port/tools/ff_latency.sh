#!/bin/bash
# ff_latency.sh -- key -> picture latency and step cadence around a fast-forward hold (#156), measured on a real
# windowed run under Xvfb with the ZEL_LAT_LOG test hook (main.c lat_log).
#
# usage: port/tools/ff_latency.sh ZELIARD GAMEDIR LOG [zeliard args...]
#   e.g. port/tools/ff_latency.sh port/zeliard zeliard /tmp/lat.txt --no-intro              (Felishika's opening talk)
#        port/tools/ff_latency.sh port/zeliard zeliard /tmp/lat.txt --no-intro --map 0 --life 800   (a cavern)
# then:  python3 port/tools/ff_latency.py /tmp/lat.txt
# env:   HOLD=seconds of the fast-forward hold (default 5), DISPLAY_NO=Xvfb display (default 9)
#
# The run: 4 s to settle, six Right / Left taps (0.18 s down, 0.6 s apart), Left Shift (fast-forward) held for
# HOLD s, then eight more tap pairs.  Needs Xvfb and xdotool.  The game dir is copied (links, and copies of the
# saves) into a temporary dir, so nothing is written to GAMEDIR; audio goes to SDL's disk driver in that dir, and
# LOG.raw keeps it (16-bit mono, 44.1 kHz) for listening or measuring.
set -u
BIN=$(readlink -f "$1"); GDIR=$(readlink -f "$2"); OUT=$3; shift 3
export DISPLAY=:${DISPLAY_NO:-9}
XV=
if ! xdotool getdisplaygeometry >/dev/null 2>&1; then Xvfb $DISPLAY -screen 0 1280x800x24 >/dev/null 2>&1 & XV=$!; sleep 1; fi
G=$(mktemp -d)
for f in "$GDIR"/*; do case $f in *.usr|*.USR) cp "$f" "$G"/ ;; *) ln -s "$f" "$G"/ ;; esac; done
HOME=$G XDG_CONFIG_HOME=$G/cfg SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-disk} SDL_DISKAUDIOFILE=$G/audio.raw ZEL_LAT_LOG=$OUT \
    timeout 120 "$BIN" --dir "$G" "$@" >"$OUT.stderr" 2>&1 &
P=$!
sleep 4
W=$(xdotool search --sync --onlyvisible --name Zeliard | head -1)
xdotool windowactivate --sync "$W" 2>/dev/null; xdotool windowfocus --sync "$W"
tap() { xdotool keydown "$1"; sleep 0.18; xdotool keyup "$1"; sleep 0.6; }
for i in 1 2 3 4 5 6; do tap Right; tap Left; done
xdotool keydown Shift_L; sleep "${HOLD:-5}"; xdotool keyup Shift_L
sleep 0.3
for i in 1 2 3 4 5 6 7 8; do tap Right; tap Left; done
sleep 1; kill $P 2>/dev/null; wait $P 2>/dev/null
cp "$G/audio.raw" "$OUT.raw" 2>/dev/null
rm -rf "$G"
[ -n "$XV" ] && kill $XV
exit 0
