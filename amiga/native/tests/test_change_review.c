#include "change_review.h"
#include "workspace.h"
#include "native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static void same(const char *path,const char *expected)
{
    char *s=read_text(path,32768);assert(s && !strcmp(s,expected));free(s);
}
int main(void)
{
    struct ChangeReview review;struct ReviewHunk hunks[REVIEW_HUNKS],stale;char *preview;int coarse;
    assert(save_text("parts.c","one\nkeep\ntwo\n",32768));
    assert(review_write("","parts.c","ONE\nkeep\nTWO\n"));
    assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==2 && !coarse);
    assert(hunks[0].a_line==1 && hunks[1].b_line==3);
    preview=review_hunk_preview("",0,hunks);assert(preview && strstr(preview,"-one\n+ONE\n"));free(preview);
    stale=hunks[1];assert(review_resolve_hunk("",0,hunks,0));
    same("parts.c","ONE\nkeep\nTWO\n");
    assert(!review_resolve_hunk("",0,&stale,1));
    assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==1);
    assert(review_resolve_hunk("",0,hunks,1));same("parts.c","ONE\nkeep\ntwo\n");
    assert(review_load(&review,"") && !review.count);
    assert(review_write("","parts.c","alpha\nkeep\nomega"));
    assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==2);
    assert(!mkdir(".review.json.new",0700));
    assert(!review_resolve_hunk("",0,hunks,0));same("parts.c","alpha\nkeep\nomega");
    assert(!rmdir(".review.json.new"));
    assert(review_resolve_hunk("",0,hunks,1));same("parts.c","ONE\nkeep\nomega");
    assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==1);
    assert(review_resolve_hunk("",0,hunks,0));same("parts.c","ONE\nkeep\nomega");
    assert(review_write("","parts.c","insert\nONE\nkeep\nchanged"));
    assert(review_hunks("",0,hunks,1,&coarse)==-2);
    assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==2);
    assert(save_text("parts.c","user edit",32768));
    assert(!review_resolve_hunk("",0,hunks,0));assert(!review_resolve_hunk("",0,hunks,1));
    assert(save_text("parts.c","insert\nONE\nkeep\nchanged",32768));
    assert(review_resolve("",0,1));

    assert(save_text("main.c","original\n",32768));
    assert(review_write("","main.c","first edit\n"));
    assert(review_write("","main.c","second edit\n"));
    assert(review_load(&review,"") && review.count==1);
    preview=review_preview("",0);assert(preview && strstr(preview,"original\n") && strstr(preview,"second edit\n"));free(preview);
    preview=review_diff_preview("",0,&coarse);assert(preview && !coarse && strstr(preview,"-original\n+second edit\n"));free(preview);
    assert(review_resolve("",0,1));same("main.c","original\n");same("main.c.bak","second edit\n");
    assert(review_load(&review,"") && review.count==0);
    assert(review_write("","main.c","accepted\n"));assert(review_resolve("",0,0));same("main.c","accepted\n");
    assert(review_write("","new.h","new file\n"));assert(review_resolve("",0,1));
    assert(read_text("new.h",32768)==NULL);same("new.h.bak","new file\n");
    assert(review_write("","main.c","interrupted revert\n"));
    assert(!mkdir(".review.json.new",0700));
    assert(!review_resolve("",0,1));same("main.c","accepted\n");
    assert(!rmdir(".review.json.new"));assert(review_resolve("",0,1));
    assert(review_write("","another.py","print(42)\n"));
    assert(!mkdir(".review.json.new",0700));assert(!review_resolve("",0,1));
    assert(!rmdir(".review.json.new"));assert(review_resolve("",0,1));
    assert(review_write("","main.c","agent edit\n"));
    assert(save_text("main.c","later user edit\n",32768));
    assert(!review_resolve("",0,1));assert(!review_resolve("",0,0));
    assert(!review_write("","main.c","do not overwrite user\n"));same("main.c","later user edit\n");
    assert(!review_write("","../escape.c","bad"));assert(!review_write("","task.txt","bad"));
    /* A full 64-file journal still has one copy-on-write snapshot slot. */
    assert(save_text("main.c","agent edit\n",32768));assert(review_resolve("",0,1));
    {int i;char name[40];
     for(i=0;i<REVIEW_MAX;i++) {
         sprintf(name,"full-%02d.c",i);assert(save_text(name,"old\nkeep\nlast\n",32768));
         assert(review_write("",name,"new\nkeep\nchanged\n"));
     }
     assert(review_hunks("",0,hunks,REVIEW_HUNKS,&coarse)==2);
     assert(review_resolve_hunk("",0,hunks,0));
     for(i=0;i<REVIEW_MAX;i++)assert(review_resolve("",0,1));
     same("full-00.c","new\nkeep\nlast\n");}
    /* Restore the conflict fixture used by the malformed-journal check. */
    assert(save_text("main.c","later user edit\n",32768));
    assert(save_text(".review.json","{invalid",32768));assert(!review_write("","main.c","bad"));
    same("main.c","later user edit\n");puts("Agent snapshots, repeated writes, accept, revert and conflict protection passed.");return 0;
}
