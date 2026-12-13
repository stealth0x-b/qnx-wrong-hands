#!/bin/bash
# demo.sh - Wrong Hands on a running QNX 8.0 target (QEMU), driven over ssh on 127.0.0.1.
# Needs: VMKEY (ssh private key for root on the VM). Optional: PORT, KNOWN, BIN, N.
set -u
VMKEY=${VMKEY:?set VMKEY}; PORT=${PORT:-2222}; N=${N:-200}
BIN=${BIN:-$(cd "$(dirname "$0")/.." && pwd)}
KNOWN=${KNOWN:-$(dirname "$VMKEY")/known_hosts}
O=(-i "$VMKEY" -o UserKnownHostsFile="$KNOWN" -o LogLevel=ERROR -o BatchMode=yes -o ConnectTimeout=8)
vm()  { ssh "${O[@]}" -p "$PORT" root@127.0.0.1 "$@"; }
say() { printf '\n== %s\n' "$*"; }
run() { echo "\$ $*"; vm "cd /data/wrong_hands && ./$*"; }
start() { vm "slay -f wh_super >/dev/null 2>&1; cd /data/wrong_hands && (nohup ./wh_super $1 </dev/null >super.log 2>&1 &) && sleep 1"; }

vm "mkdir -p /data/wrong_hands"; vm "slay -f wh_super >/dev/null 2>&1"
scp -q -P "$PORT" "${O[@]}" "$BIN/wh_super" "$BIN/whctl" "$BIN/wh_campaign" root@127.0.0.1:/data/wrong_hands/
echo "\$ uname -a"; vm uname -a

say "Without the gate (wh_super -U): the audio module moves the seat"
start -U
run whctl audio seat 65
run whctl console servo 5

say "With the gate: every actuator obeys only its owner"
start ""
run whctl audio seat 65
run whctl audio amp 7

say "A network console tries to switch the watchdog off and to steer"
run whctl console watchdog 0
run whctl console servo 5

say "The owner is obeyed, but only inside the physical envelope"
run whctl seat seat 65
run whctl seat seat 100
run whctl autopilot servo 4
run whctl autopilot servo 25

say "The autopilot goes silent: the watchdog returns the servo to neutral"
sleep 2
run whctl safety status

say "$N random commands per domain on the QNX target (5 domains)"
for d in seat audio autopilot console safety; do run wh_campaign $d "$N"; done
run whctl safety status
vm "slay -f wh_super >/dev/null 2>&1"
