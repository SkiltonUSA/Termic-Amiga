#ifndef TERMIC_CHANGE_REVIEW_H
#define TERMIC_CHANGE_REVIEW_H
#define REVIEW_MAX 64
struct ReviewEntry {char name[184]; int slot,existed;};
struct ChangeReview {struct ReviewEntry entries[REVIEW_MAX];int count;};
int review_load(struct ChangeReview *review,const char *root);
int review_write(const char *root,const char *name,const char *text);
/* Refuse if the file has been edited since the recorded agent write. */
int review_resolve(const char *root,int index,int revert);
char *review_preview(const char *root,int index);
char *review_diff_preview(const char *root,int index,int *coarse);
#define REVIEW_HUNKS 128
struct ReviewHunk {
    unsigned long before_hash,after_hash;
    unsigned a_start,a_end,b_start,b_end,a_line,b_line,a_count,b_count;
};
/* -1: unreadable; -2: too many changes (whole-file review remains available). */
int review_hunks(const char *root,int index,struct ReviewHunk *hunks,int capacity,int *coarse);
int review_resolve_hunk(const char *root,int index,const struct ReviewHunk *hunk,int revert);
char *review_hunk_preview(const char *root,int index,const struct ReviewHunk *hunk);
#endif
