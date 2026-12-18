#ifndef TERMIC_RELAY_H
#define TERMIC_RELAY_H
#include <stdio.h>
struct RelayState {
    char id[40], session[96], metric[128];
    int route_required,route_ready;
    int seq, calls, limit, readonly, result, reply_slot, effort_required, effort_ready, session_required, session_ready, images_required, images_ready, advice_required, advice_ready;
    int (*append)(const char *text);
};
/* Invalid/stale frames never execute tools. Returns -1 invalid, 0 continue, 1 done. */
int relay_message(struct RelayState *s, const char *json, char **reply);
#endif
