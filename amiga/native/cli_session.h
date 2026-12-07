#ifndef TERMIC_CLI_SESSION_H
#define TERMIC_CLI_SESSION_H
#include "cli_protocol.h"
#include "cli_terminal.h"
/* One owner port per session. A request is never freed before its reply. */
struct CliSession {
 struct MsgPort *port;
 struct CliTerminal terminal;
 char owner[TERMIC_CLI_NAME],server[TERMIC_CLI_NAME],directory[384];
 ULONG flags,pending,rejected_size;
 char rejected[TERMIC_CLI_CHUNK+1];
 LONG error;
 int launched,exited,closing,dirty;
 /* Optional raw observer for owned A314 control sessions. Called before the
  * terminal parser, on the GUI task; it must never block or retain the bytes. */
 void (*output)(void *,const unsigned char *,ULONG);
 void *output_data;
};
int cli_session_start(struct CliSession *,const char *worker,const char *directory);
int cli_session_send(struct CliSession *,ULONG kind,const void *,ULONG size,ULONG cols,ULONG rows);
void cli_session_poll(struct CliSession *);
ULONG cli_session_signals(const struct CliSession *);
/* Returns false while the worker or outstanding messages still own resources. */
int cli_session_dispose(struct CliSession *);
#endif
