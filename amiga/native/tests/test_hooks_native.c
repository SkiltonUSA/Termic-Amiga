/* Executes only synthetic ARexx hooks in an isolated acceptance drawer. */
#define main termic_worker_main
#include "../worker.c"
#undef main
static int turns,change_script,failed;
static int fixture_turn(void)
{
    turns++;
    if(change_script && !save_text("after.rexx","/* modified */\nEXIT 0\n",32768))return 20;
    return save_text("turn.txt","turn\n",32)?0:20;
}
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto done;}}while(0)
int main(int argc,char **argv)
{
    BPTR directory,previous;struct AgentProfile p;char result[128];
    if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>250)return 20;
    directory=Lock((STRPTR)argv[1],ACCESS_READ);if(!directory)return 20;previous=CurrentDir(directory);
    ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    memset(&p,0,sizeof(p));p.kind=5;strcpy(p.before_hook,"before.rexx");strcpy(p.after_hook,"after.rexx");
    CHECK(save_text("before.rexx","/* before */\nIF OPEN(f,'before.txt','W') = 0 THEN EXIT 20\nCALL WRITELN(f,'before')\nCALL CLOSE(f)\nEXIT 0\n",32768));
    CHECK(save_text("after.rexx","/* after */\nIF OPEN(f,'after.txt','W') = 0 THEN EXIT 20\nCALL WRITELN(f,'after')\nCALL CLOSE(f)\nEXIT 0\n",32768));
    CHECK(agent_lifecycle(&p,fixture_turn)==0 && turns==1);
    CHECK(pit_exists("before.txt")==1 && pit_exists("after.txt")==1 && pit_exists("turn.txt")==1);
    CHECK(DeleteFile((STRPTR)"turn.txt") && DeleteFile((STRPTR)"after.txt"));
    CHECK(save_text("before.rexx","/* failure */\nEXIT 7\n",32768));turns=0;
    CHECK(agent_lifecycle(&p,fixture_turn)==20 && turns==0 && pit_exists("turn.txt")==0 && pit_exists("after.txt")==0);
    CHECK(save_text("before.rexx","/* pass */\nEXIT 0\n",32768));change_script=1;
    CHECK(agent_lifecycle(&p,fixture_turn)==20 && turns==1 && pit_exists("after.txt")==0);
    p.readonly=1;change_script=0;turns=0;
    CHECK(agent_lifecycle(&p,fixture_turn)==0 && turns==1 && pit_exists("after.txt")==0);
done:
    snprintf(result,sizeof(result),"%s line=%d\n",failed?"FAIL":"PASS",failed);save_text("hooks.result",result,128);
    UnLock(CurrentDir(previous));return failed?20:0;
}
