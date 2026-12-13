# Codelab: "Who sent this message?" — a kernel-authenticated gatekeeper on QNX 8.0

**Time:** about 30 minutes. **Level:** you can read C; no QNX experience needed.
**You will build:** a QNX 8.0 server that opens a "door" only for one user id, and a
client that cannot lie about who it is, because the server asks the kernel.

**You will learn**

1. how a QNX server gets a name and receives messages (`name_attach`, `MsgReceive`);
2. how a client finds it and sends a synchronous message (`name_open`, `MsgSend`);
3. how the server asks the microkernel who is on the other end (`ConnectClientInfo`);
4. the four mistakes that cost us hours, so they cost you minutes.

Both programs below were built with `qcc` and run on QNX 8.0 (x86_64, QEMU) on
13 December 2026; the output shown in step 5 is the real output.

## Why this matters

On QNX everything is a process talking to other processes through messages. Sooner
or later you write a server that controls something that matters: a motor, a file,
a setting. The tempting design is to put a field `who_am_i` in the message. Any
client can write anything there. The microkernel already knows who the sender is.
You only have to ask.

## Step 0 — What you need

- QNX SDP 8.0 (the free non-commercial licence is enough) on a Linux host.
- A QNX 8.0 target you can log into as root. A QEMU image made with `mkqnximage`
  works; that is what we used.
- In every new shell on the host: `source ~/qnx800/qnxsdp-env.sh`

Check the compiler: `qcc -Vgcc_ntox86_64 -v` should print a gcc version.

## Step 1 — The server gets a name

A QNX server creates a channel and waits on it. `name_attach()` does both and
registers a name that clients can look up, so nobody needs to know process ids.

```c
name_attach_t *att = name_attach(NULL, "codelab_gate", 0);
```

`att->chid` is the channel. `MsgReceive(att->chid, ...)` blocks until something arrives.

## Step 2 — Three kinds of things arrive on that channel

This is the part most first servers get wrong. On a `name_attach` channel you receive:

| `rcvid` | what it is | what to do |
|---|---|---|
| `0` | a **pulse** (a tiny one-way notification from the kernel or a timer) | never reply; handle `_PULSE_CODE_DISCONNECT` with `ConnectDetach` |
| `> 0`, type `_IO_CONNECT` | the handshake of a client calling `name_open()` | `MsgReply(rcvid, EOK, NULL, 0)` |
| `> 0`, your own type | a real request | do the work, then `MsgReply` |

Pick your own message types **above `_IO_MAX`** so they can never be confused with
system messages: `#define MSG_OPEN_DOOR (_IO_MAX + 1)`.

A union makes the three cases easy to tell apart, because every QNX message starts
with a 16-bit type:

```c
typedef union { uint16_t type; struct _pulse pulse; door_req_t req; } gate_msg_t;
```

## Step 3 — Ask the kernel who is calling

`MsgReceive` can fill a `struct _msg_info`. Inside it, `scoid` identifies the
client's connection as the server sees it. Give that to `ConnectClientInfo()` and
the kernel returns the client's credentials:

```c
struct _msg_info info;
int rcvid = MsgReceive(att->chid, &m, sizeof m, &info);
...
struct _client_info ci;
ConnectClientInfo(info.scoid, &ci, 0);     /* 0 = we do not need the group list */
uid_t who = ci.cred.euid;                  /* effective user id, from the kernel */
```

Nothing in the message was used to decide who the sender is. That is the whole idea.

## Step 4 — The complete programs

`gate.c` (the server):

```c
/* gate.c - codelab: a QNX 8.0 server that asks the kernel who sent each message. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>

#define GATE_NAME "codelab_gate"
#define MSG_OPEN_DOOR (_IO_MAX + 1)     /* our own message type, above the system ones */
#define OWNER_UID 1001                  /* the only user id allowed to open the door   */

typedef struct { uint16_t type; } door_req_t;
typedef struct { int32_t opened; uint32_t your_uid; } door_rep_t;

typedef union {                         /* everything that can arrive on the channel */
    uint16_t type;
    struct _pulse pulse;
    door_req_t req;
} gate_msg_t;

int main(void)
{
    name_attach_t *att = name_attach(NULL, GATE_NAME, 0);
    if (att == NULL) { perror("name_attach"); return 1; }
    printf("gate: ready, the door obeys only uid %d\n", OWNER_UID);
    fflush(stdout);

    for (;;) {
        gate_msg_t m;
        struct _msg_info info;
        int rcvid = MsgReceive(att->chid, &m, sizeof m, &info);
        if (rcvid == -1) { if (errno == EINTR) continue; perror("MsgReceive"); return 1; }
        if (rcvid == 0) {                               /* a pulse, not a message */
            if (m.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(m.pulse.scoid);
            continue;
        }
        if (m.type == _IO_CONNECT) {                    /* name_open() handshake */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (m.type != MSG_OPEN_DOOR) { MsgError(rcvid, ENOSYS); continue; }

        struct _client_info ci;                         /* who is on the other end? */
        memset(&ci, 0, sizeof ci);
        if (ConnectClientInfo(info.scoid, &ci, 0) == -1) { MsgError(rcvid, EPERM); continue; }

        door_rep_t rep = { ci.cred.euid == OWNER_UID, (uint32_t)ci.cred.euid };
        printf("gate: uid %u asked -> %s\n", rep.your_uid, rep.opened ? "OPENED" : "REFUSED");
        fflush(stdout);
        MsgReply(rcvid, EOK, &rep, sizeof rep);
    }
}
```

`ask.c` (the client). It is started as root and drops to the user id you give it
**before** it connects, like a service started in its own account:

```c
/* ask.c - codelab: become a user id, then ask the gate to open the door.
 * usage: ask UID      (run as root: the program drops to UID before it connects) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <unistd.h>

#define GATE_NAME "codelab_gate"
#define MSG_OPEN_DOOR (_IO_MAX + 1)

typedef struct { uint16_t type; } door_req_t;
typedef struct { int32_t opened; uint32_t your_uid; } door_rep_t;

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: ask UID\n"); return 1; }
    int uid = atoi(argv[1]);
    if (setgid((gid_t)uid) < 0 || setuid((uid_t)uid) < 0) { perror("setuid"); return 1; }

    int coid = name_open(GATE_NAME, 0);
    if (coid < 0) { perror("name_open"); return 1; }
    door_req_t q = { MSG_OPEN_DOOR };
    door_rep_t r;
    if (MsgSend(coid, &q, sizeof q, &r, sizeof r) < 0) { perror("MsgSend"); return 1; }
    name_close(coid);
    printf("I am uid %u (says the kernel): door %s\n", r.your_uid, r.opened ? "OPENED" : "REFUSED");
    return r.opened ? 0 : 2;
}
```

Build on the host:

```sh
qcc -Vgcc_ntox86_64 -Wall -Wextra -o gate gate.c
qcc -Vgcc_ntox86_64 -Wall -Wextra -o ask  ask.c
```

Copy both to the target (for a `mkqnximage` VM, `scp -P 2222 gate ask root@127.0.0.1:/data/`).

## Step 5 — Run it on the target

```sh
./gate &
./ask 1001
./ask 1002
./ask 0
```

Real output on QNX 8.0:

```
I am uid 1001 (says the kernel): door OPENED
I am uid 1002 (says the kernel): door REFUSED
I am uid 0 (says the kernel): door REFUSED
```

and the server log:

```
gate: ready, the door obeys only uid 1001
gate: uid 1001 asked -> OPENED
gate: uid 1002 asked -> REFUSED
gate: uid 0 asked -> REFUSED
```

Look at the last line: **root is refused too.** The gate does not ask "are you
powerful?", it asks "are you the owner?". That is the difference between privilege
and authority.

## Step 6 — Four mistakes we made, so you do not have to

1. **`msg_t` is taken.** `<sys/types.h>` on QNX already defines `msg_t`. If you call
   your union `msg_t`, the compiler reports confusing errors far from the cause.
   Use another name (`gate_msg_t`).
2. **`R_OK` is taken.** `<unistd.h>` defines `R_OK` for `access()`. An `enum { R_OK, ... }`
   for your reply codes compiles into a "duplicate case value" somewhere else.
   Prefix your constants.
3. **Forgetting the `_IO_CONNECT` reply.** If the server does not answer the handshake,
   `name_open()` in the client simply hangs.
4. **Timeouts need a second half.** A client can bound a call with
   `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &ns, NULL)`
   right before `MsgSend`. But a `name_attach` channel asks the kernel to tell the
   server first: the server receives a pulse `_PULSE_CODE_UNBLOCK` whose value is the
   `rcvid` of the waiting client, and the client is released only when the server
   answers it, for example with `MsgError(m.pulse.value.sival_int, ETIMEDOUT)`.

One more, for people who test power loss in QEMU: `kill -9` of QEMU on the `.vmdk`
that `mkqnximage` produces can corrupt the 512-byte VMDK descriptor, and the VM stops
mounting its disks although the QNX filesystem is intact. Attach the raw extent
instead (`-drive file=output/disk-qemu,format=raw,if=ide`).

## Step 7 — Make it yours

- Replace the single owner with a table: actuator → owner, range, largest step.
- Add a watchdog: `timer_create(CLOCK_MONOTONIC, ...)` with `SIGEV_PULSE_INIT` delivers
  a pulse to the **same** channel, so one `MsgReceive` loop handles commands and time.
- The project this codelab comes from does both: see `src/super.c` and `src/policy.h`
  in this repository, and the 1,000-command campaign in `docs/demo-transcript.txt`.
- For production, add QNX security policies and abilities on top of user ids.

## What you learned

A QNX server does not have to believe its clients. The microkernel carries every
message, so it knows the sender, and one call brings that knowledge to your code.

MIT licence, like the rest of the repository. Author: Stealth0x.
