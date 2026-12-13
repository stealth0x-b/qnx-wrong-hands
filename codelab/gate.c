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
