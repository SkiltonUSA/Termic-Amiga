#ifndef TERMIC_NAVIGATION_STATE_H
#define TERMIC_NAVIGATION_STATE_H
/* All includes hidden/archived work; Trash is deliberately separate. */
enum { NAV_ACTIVE, NAV_HIDDEN, NAV_ARCHIVED, NAV_ALL, NAV_TRASH };
static int navigation_matches(int filter,int hidden,int archived,int deleted)
{
    if(deleted)return filter==NAV_TRASH;
    switch(filter) {
    case NAV_ACTIVE:return !hidden && !archived;
    case NAV_HIDDEN:return hidden;
    case NAV_ARCHIVED:return archived;
    case NAV_ALL:return 1;
    default:return 0;
    }
}
#endif
