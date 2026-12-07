#!/bin/bash
# suite.sh "Name=shadow,..." [states...] : shadow natives over the combat states
# FIRE=1: click Weapons Lock, then Phasers and Torpedoes in turn every 1.5 s
# KEYS=1: press flight, weapon and camera keys in turn (0.4 s each, every 0.7 s)
# SD=1: start the self-destruct countdown (18 s) half a second in
# CAMS=1: hold Delete for 20 s so the camera cycles through every shot (8f924)
cd "$(dirname "$0")"
G="$HOME/mnt/OpenAFU/Extracted/Files"
SET="$1"; shift
STATES="${@:-b.165000 f/c.170050 f/c.175050 f/c.180050 f/c.185050 f/c.190050 f/c.195000}"
for f in $STATES; do
  t=${f##*.}; w=$(( t/1000 + 25 ))
  EV=""
  if [ -n "$FIRE" ]; then
    EV="$((t+200)):m:200:355:1,$((t+300)):m:200:355:0"
    k=0
    for ((ms=t+1000; ms<w*1000-500; ms+=1500)); do
      if ((k%2)); then x=580; else x=380; fi
      EV="$EV,$ms:m:$x:264:1,$((ms+100)):m:$x:264:0"; k=$((k+1))
    done
  fi
  if [ -n "$KEYS" ]; then
    ms=$((t+500))
    for sc in 0x48 0x50 0x4b 0x4d 0x4e 0x4a 0x47 0x49 0x4f 0x51 0x39 0x1e 0x2c 0x0f 0x0e 0x1c 0x03 0x04 0x05 0x07 0x08 0x0a 0x0b 0x13 0x31 0x1f 0x10 0x11 0x12 0x14 0x16 0x17 0x18 0x19 0x02 0x06; do
      EV="$EV,$ms:k:$sc,$((ms+400)):k:$((sc|0x80))"; ms=$((ms+700))
    done
    EV=$(echo "$EV" | tr ',' '\n' | grep . | sort -n | paste -sd,)
  fi
  if [ -n "$SD" ]; then
    EV="$EV,$((t+500)):t:0x210d8c:5240"
    EV=$(echo "$EV" | tr ',' '\n' | grep . | sort -n | paste -sd,)
  fi
  if [ -n "$CAMS" ]; then
    EV="$EV,$((t+500)):k:0x53,$((t+20500)):k:0xd3"
    EV=$(echo "$EV" | tr ',' '\n' | grep . | sort -n | paste -sd,)
  fi
  echo "== $f"
  AFU_EVENTS="$EV" AFU_NATIVE=off AFU_NATIVE_SET="$SET" AFU_LOAD=$f.state AFU_GAME="$G" timeout 60 ./afu-dos-run ../../Extracted/Install/STTNG.OVL w $w f/q ../../Extracted/Game 2>&1 | grep -E "^native .*shadow|differs" | sed -E 's/ \(outside.*enough\)//; s/native //; s/same once the timer.s tick is counted/tick-same/' | cut -c1-300 | head -20
done
