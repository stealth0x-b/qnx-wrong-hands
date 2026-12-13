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
