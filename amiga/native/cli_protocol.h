#ifndef TERMIC_CLI_PROTOCOL_H
#define TERMIC_CLI_PROTOCOL_H
#include <exec/ports.h>
#define TERMIC_CLI_MAGIC 0x54434c49UL
#define TERMIC_CLI_PROTOCOL 1
#define TERMIC_CLI_CHUNK 1024
#define TERMIC_CLI_NAME 64
/* Messages and their buffers stay owned by the sender until ReplyMsg(). */
enum { CLI_INPUT=1,CLI_STOP,CLI_RESIZE,CLI_CLOSE,CLI_QUERY,
       CLI_OUTPUT=101,CLI_STATE,CLI_EXIT };
#define CLI_READY 1
#define CLI_RAW 2
#define CLI_CLOSING 4
#define CLI_MEDIUM 8
#define CLI_WAITING 16 /* outstanding console read, distinct from a running Shell */
struct CliMessage {
    struct Message message;
    ULONG magic,version,kind,flags;
    LONG result;
    ULONG length,cols,rows;
    unsigned char data[TERMIC_CLI_CHUNK];
};
#endif
