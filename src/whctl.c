/* whctl.c - run one request as a given domain.
 *   whctl <seat|audio|autopilot|console|safety> <seat|servo|amp|watchdog> VALUE
 *   whctl <domain> status
 * The tool first drops to the domain's user id (setuid), like a process
 * that was started in that domain. Exit: 0 executed, 2 refused, 1 error.
 */
#include "domains.h"
#include "policy.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static int usage(void)
{
    fprintf(stderr, "usage: whctl <seat|audio|autopilot|console|safety> <seat|servo|amp|watchdog> VALUE\n"
                    "       whctl <domain> status\n");
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return usage();
    int uid = wh_domain_uid(argv[1]);
    if (uid < 0)
        return usage();
    wh_req_t q = { WH_STATUS, 0, 0 };
    if (argc == 4) {
        unsigned a = 0;
        while (a < ACT_COUNT && strcmp(argv[2], WH_ACT[a].name) != 0)
            a++;
        if (a == ACT_COUNT)
            return usage();
        q.type = WH_COMMAND;
        q.arg = (uint16_t)a;
        q.val = atoi(argv[3]);
    } else if (argc != 3 || strcmp(argv[2], "status") != 0) {
        return usage();
    }
    if (wh_become(uid) < 0) {
        perror("setuid (run as root so the tool can enter the domain)");
        return 1;
    }
    int coid = name_open(SUPER_NAME, 0);
    if (coid < 0) {
        perror("name_open " SUPER_NAME);
        return 1;
    }
    wh_rep_t r;
    memset(&r, 0, sizeof r);
    if (MsgSend(coid, &q, sizeof q, &r, sizeof r) < 0) {
        perror("MsgSend");
        return 1;
    }
    (void)name_close(coid);

    if (q.type == WH_STATUS) {
        printf("seat %d   servo %d   amp %d   watchdog %s%s\n", r.state[ACT_SEAT], r.state[ACT_SERVO],
               r.state[ACT_AMP], r.state[ACT_WATCHDOG] ? "ON" : "OFF", r.unsafe_mode ? "   [UNSAFE MODE]" : "");
        printf("executed %u   refused: no capability %u, outside envelope %u   watchdog trips %u\n",
               r.executed, r.refused_capability, r.refused_envelope, r.watchdog_trips);
        return 0;
    }
    const wh_actuator_t *a = &WH_ACT[q.arg];
    switch (r.code) {
    case WH_OK:
        printf("EXECUTED: %s is now %d   (kernel says you are uid %u)\n", a->name, r.state[q.arg], r.uid);
        return 0;
    case WH_NO_CAPABILITY:
        printf("REFUSED NO_CAPABILITY: uid %u does not own %s (owner is uid %u). %s stays %d.\n",
               r.uid, a->name, a->owner_uid, a->name, r.state[q.arg]);
        return 2;
    case WH_OUT_OF_RANGE:
        printf("REFUSED OUT_OF_RANGE: %s accepts %d..%d. %s stays %d.\n", a->name, a->min, a->max, a->name, r.state[q.arg]);
        return 2;
    case WH_STEP_TOO_BIG:
        printf("REFUSED STEP_TOO_BIG: %s moves at most %d per command. %s stays %d.\n",
               a->name, a->max_step, a->name, r.state[q.arg]);
        return 2;
    default:
        puts("REFUSED BAD_REQUEST");
        return 2;
    }
}
