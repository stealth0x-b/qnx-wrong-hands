/* proto.h - QNX message-passing protocol of Wrong Hands. */
#ifndef WH_PROTO_H
#define WH_PROTO_H

#include <stdint.h>
#include <sys/iomsg.h>

#define SUPER_NAME "wrong_hands_supervisor"

enum {                          /* above _IO_MAX: never clashes with I/O messages */
    WH_COMMAND = _IO_MAX + 1,   /* arg = actuator, val = requested value          */
    WH_STATUS
};

/* Actuators owned by the supervisor. */
enum { ACT_SEAT = 0, ACT_SERVO, ACT_AMP, ACT_WATCHDOG, ACT_COUNT };

/* Domains = user ids. The kernel, not the client, tells the supervisor who is asking. */
enum {
    UID_SEAT_CTL  = 1001,       /* seat control module  */
    UID_AUDIO     = 1002,       /* audio / infotainment */
    UID_AUTOPILOT = 1003,       /* steering assistant   */
    UID_CONSOLE   = 1004,       /* network diagnostics console */
    UID_SAFETY    = 1005        /* safety domain        */
};

enum { WH_OK = 0, WH_NO_CAPABILITY, WH_OUT_OF_RANGE, WH_STEP_TOO_BIG, WH_BAD_REQUEST };

typedef struct {
    uint16_t type;
    uint16_t arg;
    int32_t  val;
} wh_req_t;

typedef struct {
    int32_t  code;              /* WH_*                                            */
    uint32_t uid;               /* who the kernel says you are                     */
    int32_t  state[ACT_COUNT];  /* seat 0..100, servo -30..30, amp 0..10, watchdog 0/1 */
    uint32_t executed;          /* commands that moved an actuator                 */
    uint32_t refused_capability;
    uint32_t refused_envelope;
    uint32_t watchdog_trips;    /* times the watchdog returned the servo to neutral */
    uint32_t unsafe_mode;       /* 1 = authority check switched off (negative control) */
} wh_rep_t;

#endif
