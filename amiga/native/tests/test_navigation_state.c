#include <assert.h>
#include "../navigation_state.h"
int main(void)
{
    int h,a,d;
    for(h=0;h<2;h++)for(a=0;a<2;a++)for(d=0;d<2;d++) {
        assert(navigation_matches(NAV_ACTIVE,h,a,d)==(!h && !a && !d));
        assert(navigation_matches(NAV_HIDDEN,h,a,d)==(h && !d));
        assert(navigation_matches(NAV_ARCHIVED,h,a,d)==(a && !d));
        assert(navigation_matches(NAV_ALL,h,a,d)==!d);
        assert(navigation_matches(NAV_TRASH,h,a,d)==d);
        assert(!navigation_matches(999,h,a,d));
    }
    /* Restoring Trash retains the independent hidden/archive classifications. */
    assert(!navigation_matches(NAV_ACTIVE,1,1,0));
    assert(navigation_matches(NAV_HIDDEN,1,1,0));
    assert(navigation_matches(NAV_ARCHIVED,1,1,0));
    assert(navigation_matches(NAV_ALL,1,1,0));
    return 0;
}
