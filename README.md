# qnx-wrong-hands — actuators obey only their owner

In a software-defined vehicle dozens of modules share one computer. The audio
module has no business moving a seat. A network diagnostics console has no
business steering, or switching a safety watchdog off. Yet when every module can
reach every actuator, one bug or one open port is enough.

**Wrong Hands is a QNX 8.0 actuator supervisor.** One process owns the actuators.
Every command reaches it by synchronous message passing, and it never trusts what
the sender says about itself: it asks the **QNX kernel** who is on the other end of
the connection. A domain can move only the actuators it owns, and only inside
their physical envelope.

## Why this matters now (public sources, checked 13 Dec 2026)

- **NHTSA recall 26V691 (Ford 26S77), filed 20 Oct 2026:** on 36,994 Lincoln Navigator
  vehicles the front passenger seat can move or recline uncommanded through the chauffeur
  feature of the *rear audio control module*; the remedy disables that feature in software.
  Report: https://static.nhtsa.gov/odi/rcl/2026/RCLRPT-26V691-7161.pdf
  (The reported trigger there is phantom touch input, not a hostile module: the point is
  that an audio module had a path to a seat motor at all.)
- **CISA advisory ICSA-26-344-03, 10 Dec 2026, Dynon SkyView HDX flight displays:** among
  the reported flaws, an unauthenticated network console that can disable the safety
  watchdogs, and no software interlock on the autopilot servo command path; no fix listed.
  https://www.cisa.gov/news-events/ics-advisories/icsa-26-344-03

Wrong Hands is not a fix for those products. It demonstrates the missing property:
an actuator, and a watchdog, should answer only to the domain that owns them.

## The function, in plain words

```
 any module ──MsgSend──►  supervisor
                            1. who are you?   ConnectClientInfo() -> effective user id, from the kernel
                            2. do you own this actuator?            no  -> REFUSED NO_CAPABILITY
                            3. is the value in range?               no  -> REFUSED OUT_OF_RANGE
                            4. is the step small enough?            no  -> REFUSED STEP_TOO_BIG
                            5. move it, count it
 watchdog (inside the supervisor): servo owner silent for 1 s -> servo back to neutral
                                   only the safety domain may switch it off
```

| actuator | owner (domain / uid) | range | max step per command |
|---|---|---|---|
| seat | seat control / 1001 | 0..100 | 20 |
| servo (steering) | autopilot / 1003 | -30..30 | 5 |
| amp (volume) | audio / 1002 | 0..10 | 10 |
| watchdog | safety / 1005 | off/on | - |

The network console (uid 1004) owns nothing.

## Result on real QNX 8.0 (QEMU x86_64)

`host/demo.sh` on the target (full transcript in `docs/demo-transcript.txt`):

| who asked what | without the gate (`wh_super -U`) | with the gate |
|---|---|---|
| audio: move the seat | **EXECUTED** | REFUSED NO_CAPABILITY |
| console: steer | **EXECUTED** | REFUSED NO_CAPABILITY |
| console: watchdog off | | REFUSED NO_CAPABILITY |
| audio: volume 7 | | EXECUTED (its own actuator) |
| seat control: seat +15 | | EXECUTED |
| seat control: seat +35 in one go | | REFUSED STEP_TOO_BIG |
| autopilot goes silent | | watchdog returns the servo to neutral |

`wh_campaign`, run **on the QNX target**: 200 random commands from each of the 5 domains,
each process really running under its own user id. The expected outcome is computed
independently by the campaign and the actuator state is read back after every command.

```
1,000 commands
  on actuators the sender does NOT own:  806   executed: 0
  on its own actuator, inside envelope:   71   refused by mistake: 0
  on its own actuator, outside envelope: 123   executed: 0
```

The `-U` mode is kept in the code **deliberately wrong**, as the negative control.

## How QNX is used

| piece | QNX mechanism | file |
|---|---|---|
| identity of the sender | `MsgReceive` with `struct _msg_info`, then `ConnectClientInfo(info.scoid, ...)`: the effective uid comes from the kernel | `src/super.c` |
| commands | synchronous `MsgSend` / `MsgReply`, `name_attach` / `name_open`, message types above `_IO_MAX` | `src/proto.h` |
| watchdog | `timer_create(CLOCK_MONOTONIC)` + `SIGEV_PULSE_INIT`: a 100 ms pulse on the same channel as the commands | `src/super.c` |
| domains | separate processes under separate user ids (`setuid` before connecting) | `src/domains.h` |
| policy | one table: owner, range, step | `src/policy.h` |

## What is simulated (honest)

There is no car. Seat, servo and amplifier are numbers inside the supervisor, and the
"modules" are the command-line tool started in each domain. What is real and runs on
QNX 8.0: the processes, their user ids, the kernel-provided identity, the message
passing, the watchdog timer and every decision.

## Codelab

A 30-minute tutorial that builds the core of this project from zero, with every mistake we made on the way: [codelab/README.md](codelab/README.md).

## Build and run

QNX SDP 8.0, target x86_64 (QEMU image made with `mkqnximage`).

```sh
source ~/qnx800/qnxsdp-env.sh
make            # wh_super, whctl, wh_campaign  (qcc -Wall -Wextra, no warnings)
```

On the target, as root (the tools drop to the domain's uid themselves):

```sh
./wh_super &
./whctl audio seat 65          # REFUSED NO_CAPABILITY
./whctl seat seat 65           # EXECUTED
./whctl console watchdog 0     # REFUSED NO_CAPABILITY
./whctl safety status
./wh_campaign audio 200
```

Whole demo from a Linux host: `VMKEY=path/to/ssh_key host/demo.sh`

## Limitations

- Actuators are simulated (see above).
- Domains are told apart by user id only. A production system would add QNX
  security policies (secpol) and abilities, and start each module in its domain
  from the boot script instead of using a tool that drops privileges.
- The envelope is a fixed table; a real one depends on vehicle state (speed, gear).
- A demonstration, not a certified safety function.

## License

MIT — Stealth0x
