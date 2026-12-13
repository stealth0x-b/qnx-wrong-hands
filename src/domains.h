/* domains.h - domain names for the command-line tools. */
#ifndef WH_DOMAINS_H
#define WH_DOMAINS_H

#include <string.h>
#include <unistd.h>
#include "proto.h"

static inline int wh_domain_uid(const char *name)
{
    if (strcmp(name, "seat") == 0)      return UID_SEAT_CTL;
    if (strcmp(name, "audio") == 0)     return UID_AUDIO;
    if (strcmp(name, "autopilot") == 0) return UID_AUTOPILOT;
    if (strcmp(name, "console") == 0)   return UID_CONSOLE;
    if (strcmp(name, "safety") == 0)    return UID_SAFETY;
    return -1;
}

/* Become that domain for good: after this the process cannot go back. */
static inline int wh_become(int uid)
{
    if (setgid((gid_t)uid) < 0 || setuid((uid_t)uid) < 0)
        return -1;
    return (getuid() == (uid_t)uid && geteuid() == (uid_t)uid) ? 0 : -1;
}

#endif
