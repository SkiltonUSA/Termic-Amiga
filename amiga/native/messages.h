#ifndef TERMIC_MESSAGES_H
#define TERMIC_MESSAGES_H
#include "profiles.h"
#define MESSAGE_MAX 16
#define MESSAGE_LIMIT 4096
#define MESSAGES_LIMIT 196608
#define MESSAGE_JOB_LIMIT 16384
enum {MESSAGE_WAITING,MESSAGE_SENDING,MESSAGE_ATTENTION,MESSAGE_SENT};
struct Followup {
    unsigned long id;
    char path[384],profile[32],route[32],model[128],text[MESSAGE_LIMIT+1];
    int kind,readonly,resume,state;
};
struct MessageQueue {struct Followup items[MESSAGE_MAX];int count,paused;unsigned long next_id;};
int messages_load(struct MessageQueue *queue,const char *path);
int messages_save(const struct MessageQueue *queue,const char *path);
int messages_add(struct MessageQueue *queue,const char *path,const struct AgentProfile *profile,const char *text);
int messages_remove(struct MessageQueue *queue,int index);
int messages_next(const struct MessageQueue *queue);
int message_profile_matches(const struct Followup *item,const struct AgentProfile *profile);
int message_job_write(const char *root,const struct Followup *item);
int message_job_read(const char *root,struct Followup *item);
int message_result_write(const char *root,unsigned long id,int result);
int message_result_read(const char *root,unsigned long id,int *result);
#endif
