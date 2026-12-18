#ifndef TERMIC_DIAGNOSTICS_H
#define TERMIC_DIAGNOSTICS_H
#include <stddef.h>
#define DIAGNOSTIC_MAX 64
struct Diagnostic {char path[184],message[240];long line,column;};
/* Only complete lines are stable. A partial last line may change as data arrives. */
struct DiagnosticCursor {size_t offset; int complete;};
int diagnostics_update(const char *log,struct Diagnostic *rows,int limit,struct DiagnosticCursor *cursor);
int diagnostics_parse(const char *log,struct Diagnostic *rows,int limit);
#endif
