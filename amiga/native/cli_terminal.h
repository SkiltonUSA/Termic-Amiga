#ifndef TERMIC_CLI_TERMINAL_H
#define TERMIC_CLI_TERMINAL_H
#include <stddef.h>
#define CLI_TERM_MAX_COLS 240
#define CLI_TERM_MAX_ROWS 120
#define CLI_TERM_HISTORY 128
struct CliCell { unsigned char ch,fg,bg,bold; };
struct CliTerminal {
    struct CliCell *cells,*history;
    int cols,rows,x,y,saved_x,saved_y,history_count,history_start;
    int state,param_count,params[16],private_csi,wrap_pending;
    unsigned char fg,bg,bold;
    unsigned long revision,discarded;
};
int cli_terminal_init(struct CliTerminal *,int cols,int rows);
void cli_terminal_free(struct CliTerminal *);
int cli_terminal_resize(struct CliTerminal *,int cols,int rows);
void cli_terminal_feed(struct CliTerminal *,const unsigned char *,size_t);
/* Caller frees returned TextEditor.mcc text. Only generated colour escapes
 * are emitted; program output cannot inject MUI formatting or commands. */
char *cli_terminal_display(const struct CliTerminal *);
/* A replacement of whole logical lines, including their colour escapes.
 * Byte offsets address generated text; coordinates address visible text. */
struct CliPatch {size_t start,old_end,new_end;int first,last,column;};
int cli_display_patch(const char *old,const char *next,struct CliPatch *);
#endif
