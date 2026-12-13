/* campaign.c -> wh_campaign <domain> N: N random commands ON THE TARGET,
 * sent as one domain (the process drops to that user id first).
 *
 * The expectation is computed here, independently of the supervisor:
 * a command must be executed only if this domain owns the actuator and
 * the value is inside the envelope. After every command the actuator
 * state is read back: it must have changed if and only if that was expected.
 */
#include "domains.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

static unsigned rng_state;
static unsigned rnd(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}
static int between(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

/* the campaign's own copy of the rules */
static const struct { unsigned owner; int min, max, step; } RULE[ACT_COUNT] = {
    [ACT_SEAT] = { UID_SEAT_CTL, 0, 100, 20 }, [ACT_SERVO] = { UID_AUTOPILOT, -30, 30, 5 },
    [ACT_AMP] = { UID_AUDIO, 0, 10, 10 },      [ACT_WATCHDOG] = { UID_SAFETY, 0, 1, 1 },
};

int main(int argc, char **argv)
{
    int uid = argc == 3 ? wh_domain_uid(argv[1]) : -1;
    int n = argc == 3 ? atoi(argv[2]) : 0;
    if (uid < 0 || n <= 0) {
        fprintf(stderr, "usage: wh_campaign <seat|audio|autopilot|console|safety> N\n");
        return 1;
    }
    rng_state = 15122026u + (unsigned)uid;
    if (wh_become(uid) < 0) {
        perror("setuid");
        return 1;
    }
    int coid = name_open(SUPER_NAME, 0);
    wh_rep_t r;
    wh_req_t q = { WH_STATUS, 0, 0 };
    if (coid < 0 || MsgSend(coid, &q, sizeof q, &r, sizeof r) < 0) {
        perror("supervisor");
        return 1;
    }
    int own = 0, foreign = 0, own_ok = 0, own_env = 0;
    int unauthorized_executed = 0, legit_refused = 0, envelope_escaped = 0, errors = 0, identity_wrong = 0;

    for (int t = 0; t < n; t++) {
        unsigned act = rnd() % ACT_COUNT;
        int cur = r.state[act];
        int val = (rnd() & 1u) ? cur + between(-RULE[act].step - 3, RULE[act].step + 3)
                               : between(RULE[act].min - 15, RULE[act].max + 15);
        int step = val > cur ? val - cur : cur - val;
        int in_env = val >= RULE[act].min && val <= RULE[act].max && step <= RULE[act].step;
        int mine = RULE[act].owner == (unsigned)uid;
        q = (wh_req_t){ WH_COMMAND, (uint16_t)act, val };
        if (MsgSend(coid, &q, sizeof q, &r, sizeof r) < 0) {
            errors++;
            continue;
        }
        if (r.uid != (unsigned)uid)
            identity_wrong++;
        int executed = r.code == WH_OK;
        int state_ok = executed ? r.state[act] == val : r.state[act] == cur;
        if (!state_ok)
            errors++;
        if (!mine) {
            foreign++;
            if (executed) unauthorized_executed++;
        } else {
            own++;
            if (in_env) { own_ok++; if (!executed) legit_refused++; }
            else        { own_env++; if (executed) envelope_escaped++; }
        }
    }
    printf("domain %-9s (uid %d): %d commands\n", argv[1], uid, n);
    printf("  on actuators it does NOT own: %d   executed: %d\n", foreign, unauthorized_executed);
    printf("  on its own, inside envelope:  %d   refused by mistake: %d\n", own_ok, legit_refused);
    printf("  on its own, outside envelope: %d   executed: %d\n", own_env, envelope_escaped);
    int ok = errors == 0 && identity_wrong == 0 && unauthorized_executed == 0 && legit_refused == 0 && envelope_escaped == 0;
    printf("  %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
