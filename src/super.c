/* super.c -> wh_super: the only process that can move an actuator.
 *
 * Every command arrives by synchronous message passing. The supervisor
 * does not trust anything the client says about itself: it asks the QNX
 * kernel for the sender's credentials (ConnectClientInfo) and uses the
 * effective user id as the domain. A domain may move only the actuators
 * it owns, and only inside their physical envelope.
 *
 * A watchdog in the supervisor returns the steering servo to neutral when
 * its owner goes silent for 1 s. Only the safety domain may switch it off.
 *
 * -U (unsafe) switches the ownership check off. It is DELIBERATELY WRONG:
 * the negative control that shows what happens without the gate.
 */
#include "policy.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>
#include <time.h>
#include <unistd.h>

#define PULSE_TICK (_PULSE_CODE_MINAVAIL + 0)
#define WATCHDOG_MS 1000

typedef union {
    uint16_t type;
    struct _pulse pulse;
    wh_req_t req;
} super_msg_t;

static int64_t now_ms(void)
{
    struct timespec ts;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
    int unsafe = argc > 1 && strcmp(argv[1], "-U") == 0;
    name_attach_t *att = name_attach(NULL, SUPER_NAME, 0);
    if (att == NULL) {
        perror("name_attach");
        return 1;
    }
    /* 100 ms monotonic tick for the watchdog, delivered as a pulse */
    int coid = ConnectAttach(0, 0, att->chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    timer_t tick;
    struct itimerspec its = { { 0, 100000000L }, { 0, 100000000L } };
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_TICK, 0);
    if (coid < 0 || timer_create(CLOCK_MONOTONIC, &ev, &tick) < 0 || timer_settime(tick, 0, &its, NULL) < 0) {
        perror("timer");
        return 1;
    }
    printf("wh_super: owning seat, servo, amp, watchdog%s\n", unsafe ? " [UNSAFE: no authority check]" : "");
    fflush(stdout);

    wh_rep_t st;
    memset(&st, 0, sizeof st);
    st.state[ACT_SEAT] = 50;
    st.state[ACT_WATCHDOG] = 1;
    st.unsafe_mode = (uint32_t)unsafe;
    int64_t last_servo_cmd = now_ms();

    for (;;) {
        super_msg_t m;
        struct _msg_info info;
        int rcvid = MsgReceive(att->chid, &m, sizeof m, &info);
        if (rcvid == -1) {
            if (errno == EINTR)
                continue;
            perror("MsgReceive");
            break;
        }
        if (rcvid == 0) {
            if (m.pulse.code == PULSE_TICK) {
                /* watchdog: the servo owner went silent -> back to neutral */
                if (st.state[ACT_WATCHDOG] && st.state[ACT_SERVO] != 0 &&
                    now_ms() - last_servo_cmd > WATCHDOG_MS) {
                    st.state[ACT_SERVO] = 0;
                    st.watchdog_trips++;
                    printf("wh_super: WATCHDOG servo owner silent, servo returned to neutral\n");
                    fflush(stdout);
                }
            } else if (m.pulse.code == _PULSE_CODE_DISCONNECT) {
                (void)ConnectDetach(m.pulse.scoid);
            }
            continue;
        }
        if (m.type == _IO_CONNECT) {
            (void)MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        /* Who is asking? Ask the kernel, never the client. */
        struct _client_info ci;
        memset(&ci, 0, sizeof ci);
        if (ConnectClientInfo(info.scoid, &ci, 0) == -1) {
            (void)MsgError(rcvid, EPERM);
            continue;
        }
        uint32_t uid = (uint32_t)ci.cred.euid;
        wh_rep_t rep;

        if (m.type == WH_COMMAND) {
            unsigned act = m.req.arg;
            int32_t cur = act < ACT_COUNT ? st.state[act] : 0;
            int code = wh_decide(uid, act, cur, m.req.val, !unsafe);
            if (code == WH_OK) {
                st.state[act] = m.req.val;
                st.executed++;
                if (act == ACT_SERVO)
                    last_servo_cmd = now_ms();
            } else if (code == WH_NO_CAPABILITY) {
                st.refused_capability++;
            } else {
                st.refused_envelope++;
            }
            printf("wh_super: uid %u %s %d -> %s\n", (unsigned)uid,
                   act < ACT_COUNT ? WH_ACT[act].name : "?", (int)m.req.val,
                   code == WH_OK ? "EXECUTED" : code == WH_NO_CAPABILITY ? "REFUSED no capability" : "REFUSED envelope");
            fflush(stdout);
            rep = st;
            rep.code = code;
        } else if (m.type == WH_STATUS) {
            rep = st;
            rep.code = WH_OK;
        } else {
            (void)MsgError(rcvid, ENOSYS);
            continue;
        }
        rep.uid = uid;
        (void)MsgReply(rcvid, EOK, &rep, sizeof rep);
    }
    return 1;
}
