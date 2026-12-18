/* No user drawers or remote services. Run inside a temporary directory. */
#define APP_PROFILES "profiles"
#define APP_TEMP_ROOT "session"
#include "../settings_exchange.h"
#include "../profiles.h"
#include <assert.h>
#include <sys/stat.h>
#include <stdlib.h>

static void file_is(const char *name,const char *expected)
{
    char *value=read_preference(name,180);
    assert(value && !strcmp(value,expected));free(value);
}
int main(void)
{
    const char *reply="{\"profile\":\"work\",\"revision\":\"0123456789abcdef0123456789abcdef01234567\",\"scope\":\"layout\",\"data\":\"1 1 1 0 1 22 65 23 100 100\"}";
    const char *bad[]={"","123","/","../x","home//other","home:work","ab cd","$y","work\n","a12345678901234567890",NULL};
    char *args[]={"Termic","--profile","Work","--build","--project","example",NULL};
    char **argv=args,path[180],*raw;
    int argc=6,i;
    cJSON *opts=cJSON_Parse("{\"profile\":\"work\",\"scope\":\"layout\",\"operation\":\"fetch\"}");
    struct AgentProfiles *agents=calloc(1,sizeof(*agents));
    assert(agents);profiles_defaults(agents);
    assert(!mkdir("profiles",0700) && !mkdir("session",0700));
    assert(!mkdir("profiles/work",0700) && !mkdir("session/work",0700));
    assert(!mkdir("default",0700) && !mkdir("env",0700));
    assert(save_text("default/api-key","default-key",24));
    assert(save_text("env/mcp-enabled","1",4));
    assert(app_args(&argc,&argv) && argc==4 && !strcmp(argv[1],"--build"));
    assert(!strcmp(APP_ID,"work") && !strcmp(app_profile.args," --profile work"));
    assert(!strcmp(APP_FILE(last,"last-workspace"),"profiles/work/last-workspace"));
    assert(!strcmp(app_profile.port,"Termic.Schedule.1.work"));
    file_is("projects-drawer","profiles/work/Projects");
    assert(!read_preference("mcp-enabled",8) && !read_preference("api-key",64));
    assert(save_text("profiles/work/api-key","work-key",24));
    file_is("api-key","work-key");
    assert(save_text("session/work/api-key","temporary",24));file_is("api-key","temporary");
    assert(save_text("profiles/work/agents.json","fixture",22));
    file_is("agents.json","fixture");
    for(i=0;bad[i];i++)assert(!app_select(bad[i]) && !strcmp(APP_ID,"work"));
    assert(ui_record(opts,reply));ui_sync_path(path,"layout",0);assert(!read_text(path,40));
    ui_sync_path(path,"layout",1);raw=read_text(path,4096);
    assert(raw && !strcmp(raw,reply));free(raw);
    assert(!ui_record(opts,"{}") && !ui_record(opts,"{"));
    assert(app_select("home") && !ui_record(opts,reply));
    assert(!read_preference("api-key",64) && !read_preference("agents.json",32));
    assert(app_select("work"));cJSON_Delete(opts);
    opts=cJSON_Parse("{\"profile\":\"work\",\"scope\":\"layout\",\"operation\":\"publish\"}");
    assert(ui_record(opts,reply) && !read_text(path,4096));
    ui_sync_path(path,"layout",0);raw=read_text(path,40);assert(ui_revision(raw));free(raw);
    cJSON_Delete(opts);
    assert(app_select("DEFAULT") && !APP_NAMED && !*app_profile.args);
    file_is("api-key","default-key");file_is("mcp-enabled","1");
    free(agents);return 0;
}
