/* Studio313, Dominic Skilton - 17 December 2026. AGPL-3.0-or-later.
 * Splitter weights are relative, so a saved layout can move between screens. */
#ifndef TERMIC_PANEL_PREFS_H
#define TERMIC_PANEL_PREFS_H
#include <stdio.h>
struct PanelPrefs {int left, right, light, setup; unsigned nav,center,files,upper,lower;};
#define PANEL_DEFAULTS {1,1,0,0,22,65,23,100,100}
static inline int panel_parse(struct PanelPrefs *out,const char *text)
{
    struct PanelPrefs v;
    char tail;
    /* Whitespace in scanf can match zero bytes. Don't parse version 10 as
       version 1 with a hidden panel. */
    if(!text || text[0]!='1' || text[1]!=' ' || sscanf(text+2,"%d %d %d %d %u %u %u %u %u %c",&v.left,&v.right,
        &v.light,&v.setup,&v.nav,&v.center,&v.files,&v.upper,&v.lower,&tail)!=9)return 0;
    if((unsigned)(v.left|v.right|v.light|v.setup)>1 ||
       !v.nav || !v.center || !v.files || !v.upper || !v.lower ||
       (v.nav|v.center|v.files|v.upper|v.lower)>65535)return 0;
    *out=v;return 1;
}
static inline void panel_format(char *out,const struct PanelPrefs *v)
{
    snprintf(out,96,"1 %d %d %d %d %u %u %u %u %u",v->left,v->right,v->light,v->setup,
        v->nav,v->center,v->files,v->upper,v->lower);
}
#endif
