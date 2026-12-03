#ifndef TERMIC_PROJECT_SEARCH_H
#define TERMIC_PROJECT_SEARCH_H
#define SEARCH_MAX 128
#define SEARCH_DEPTH 8
struct SearchHit {char path[184],excerpt[100];unsigned line,column;};
struct SearchFrame;
struct ProjectSearch {
    char root[384],query[80];
    struct SearchFrame *frames;
    struct SearchHit hits[SEARCH_MAX];
    unsigned count,entries,files,skipped;
    int depth,running,limited,failed,match_case;
};
/* Initialize the state to zero before first use.
 * One directory entry / at most one 32KB source file per step. */
int project_search_start(struct ProjectSearch *s,const char *root,const char *query,int match_case);
int project_search_step(struct ProjectSearch *s);
void project_search_close(struct ProjectSearch *s);
#endif
