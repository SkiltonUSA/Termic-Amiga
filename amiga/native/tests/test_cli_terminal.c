#include "../cli_terminal.h"
#include "../input_cursor.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void send(struct CliTerminal *t,const char *s){cli_terminal_feed(t,(const unsigned char *)s,strlen(s));}
static void row(struct CliTerminal *t,int y,const char *s)
{int x;for(x=0;s[x];x++)assert(t->cells[y*t->cols+x].ch==(unsigned char)s[x]);}
static void patch(const char *old,const char *next)
{
 struct CliPatch p;char *rebuilt;size_t n;
 if(!strcmp(old,next)){assert(!cli_display_patch(old,next,&p));return;}
 assert(cli_display_patch(old,next,&p));
 n=p.start+(p.new_end-p.start)+strlen(old+p.old_end);
 rebuilt=malloc(n+1);assert(rebuilt);
 memcpy(rebuilt,old,p.start);memcpy(rebuilt+p.start,next+p.start,p.new_end-p.start);
 strcpy(rebuilt+p.new_end,old+p.old_end);assert(!strcmp(rebuilt,next));free(rebuilt);
}
static void patches(void)
{
 struct CliPatch p;char old[4096],next[4096];int i,j;
 const char *cases[]={"", "a", "a\n", "\n\n", "a\nb\nc", "a\nchanged\nc",
  "\033P[98D898]green\nlast", "\033P[F08080]red\nlast"};
 for(i=0;i<8;i++)for(j=0;j<8;j++)patch(cases[i],cases[j]);
 old[0]=0;for(i=0;i<120;i++)strcat(old,"history row\n");strcat(old,"prompt");
 strcpy(next,old);strcat(next,"!");patch(old,next);
 assert(cli_display_patch(old,next,&p) && p.first==120 && p.last==120 && p.column==6);
 assert(p.new_end-p.start==7); /* old history is not imported again */
}
static void cursor_bounds(void)
{
 int x,y;
 assert(terminal_bottom(83,11,13)==936);
 assert(terminal_bottom(11,11,13)==0 && terminal_bottom(9,11,13)==0);
 assert(terminal_caret(0,0,8,13,0,640,325,&x,&y) && x==0 && y==11);
 assert(terminal_caret(79,152,8,13,128*13,640,325,&x,&y) && x==632 && y==323);
 assert(!terminal_caret(79,152,8,13,0,640,325,&x,&y)); /* reviewing history */
 assert(!terminal_caret(1,2,8,13,39,640,325,&x,&y));
 assert(!terminal_caret(80,0,8,13,0,640,325,&x,&y));
 assert(!terminal_caret(-1,0,8,13,0,640,325,&x,&y));
 assert(!terminal_caret(0,0,8,0,0,640,325,&x,&y));
}
int main(void)
{
 struct CliTerminal t,u;char *text;int i;const char *stream="start\rREADY\n\033[31mred\033[0m\n\033[2DXX\2332;3H!";
 cursor_bounds();patches();assert(cli_terminal_init(&t,20,5));send(&t,"hello\rHi");row(&t,0,"Hillo");
 send(&t,"\033[K");row(&t,0,"Hi   ");send(&t,"\nnext\b!");row(&t,1,"nex!");
 send(&t,"\033[2J\033[H\033[32mgreen\033[0m");row(&t,0,"green");assert(t.cells[0].fg==2);
 text=cli_terminal_display(&t);assert(text && strstr(text,"\033P[98D898]green"));free(text);
 send(&t,"\033]8;;https://example.invalid\7safe\033]8;;\7");row(&t,0,"greensafe");
 text=cli_terminal_display(&t);assert(!strstr(text,"https://"));free(text);
 send(&t,"\033[2J\033[Habcd\033[3G\033[2@XY");row(&t,0,"abXYcd");
 send(&t,"\033[3G\033[2P");row(&t,0,"abcd  ");send(&t,"\033[2X");row(&t,0,"ab    ");
 send(&t,"\033[2;1Htwo\033[3;1Hthree\033[2;1H\033[L");row(&t,1,"     ");row(&t,2,"two");
 send(&t,"\033[M");row(&t,1,"two");row(&t,2,"three");
 cli_terminal_free(&t);assert(cli_terminal_init(&t,20,5));assert(cli_terminal_init(&u,20,5));
 send(&t,stream);for(i=0;stream[i];i++)cli_terminal_feed(&u,(const unsigned char *)stream+i,1);
 assert(t.x==u.x && t.y==u.y && !memcmp(t.cells,u.cells,20*5*sizeof(*t.cells)));cli_terminal_free(&u);
 send(&t,"\033[999999999999999;999999999999999H!");assert(t.x==19 && t.y==4);
 send(&t,"\033[1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17m");
 cli_terminal_free(&t);assert(cli_terminal_init(&t,4,3));send(&t,"abcdX");row(&t,0,"abcd");row(&t,1,"X");
 send(&t,"\r\nend");assert(cli_terminal_resize(&t,8,1));assert(t.y==0 && t.history_count==2);row(&t,0,"end");
 assert(cli_terminal_resize(&t,12,5));assert(t.history_count==2);row(&t,0,"end");
 for(i=0;i<300;i++)send(&t,"\nline");assert(t.history_count==CLI_TERM_HISTORY);
 assert(!cli_terminal_resize(&t,CLI_TERM_MAX_COLS+1,5));assert(t.cols==12);
 assert(!cli_terminal_resize(&t,0,5));assert(!cli_terminal_resize(&t,12,0));
 text=cli_terminal_display(&t);assert(text && strlen(text)<10000);free(text);
 assert(cli_terminal_resize(&t,CLI_TERM_MAX_COLS,CLI_TERM_MAX_ROWS));
 text=cli_terminal_display(&t);assert(text);free(text);cli_terminal_free(&t);
 puts("CLI terminal: incremental escapes, cursor/erase, colours, bounded history and resize PASS");return 0;
}
