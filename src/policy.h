/* policy.h - who owns which actuator, and the physical envelope of each. */
#ifndef WH_POLICY_H
#define WH_POLICY_H

#include "proto.h"

typedef struct {
    const char *name;
    uint32_t owner_uid;     /* the only domain allowed to command it */
    int32_t min, max;       /* allowed range                         */
    int32_t max_step;       /* largest change per command            */
} wh_actuator_t;

static const wh_actuator_t WH_ACT[ACT_COUNT] = {
    [ACT_SEAT]     = { "seat",     UID_SEAT_CTL,  0,   100, 20  },
    [ACT_SERVO]    = { "servo",    UID_AUTOPILOT, -30, 30,  5   },
    [ACT_AMP]      = { "amp",      UID_AUDIO,     0,   10,  10  },
    [ACT_WATCHDOG] = { "watchdog", UID_SAFETY,    0,   1,   1   },
};

/* Pure decision: may this uid move this actuator from cur to val? */
static inline int wh_decide(uint32_t uid, unsigned act, int32_t cur, int32_t val, int check_owner)
{
    if (act >= ACT_COUNT)
        return WH_BAD_REQUEST;
    const wh_actuator_t *a = &WH_ACT[act];
    if (check_owner && uid != a->owner_uid)
        return WH_NO_CAPABILITY;
    if (val < a->min || val > a->max)
        return WH_OUT_OF_RANGE;
    int32_t step = val > cur ? val - cur : cur - val;
    if (step > a->max_step)
        return WH_STEP_TOO_BIG;
    return WH_OK;
}

#endif
