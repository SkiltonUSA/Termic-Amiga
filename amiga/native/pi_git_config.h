#ifndef TERMIC_PI_GIT_CONFIG_H
#define TERMIC_PI_GIT_CONFIG_H
#include "vendor/cJSON.h"
#include <string.h>
/* Existing CLI/menu actions share the same Pi settings as the Git dialog. */
static const char *pi_git_action(const char *action)
{
    if(!strcmp(action,"--status") || !strcmp(action,"--init"))return "status";
    if(!strcmp(action,"--branches"))return "branches";
    if(!strcmp(action,"--branch"))return "create";
    if(!strcmp(action,"--checkout"))return "checkout";
    if(!strcmp(action,"--diff"))return "diff";
    if(!strcmp(action,"--commit"))return "sync";
    return NULL;
}
static int pi_git_review(const char *action)
{
 static const char *actions[]={"prepare","changes","history","compare","stage","unstage","stage-hunk","unstage-hunk",
  "commit-staged","conflicts","resolve-ours","resolve-theirs","issues","pulls","issue","pull-review"};
 unsigned i;for(i=0;i<sizeof(actions)/sizeof(*actions);i++)if(!strcmp(action,actions[i]))return 1;return 0;
}
static int pi_git_snapshot(const char *action)
{
    return !strcmp(action,"sync") || !strcmp(action,"pr") || !strcmp(action,"prepare");
}
#endif
