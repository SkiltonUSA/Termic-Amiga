#include "cli_terminal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static struct CliCell blank(const struct CliTerminal *t)
{struct CliCell c;c.ch=' ';c.fg=t->fg;c.bg=t->bg;c.bold=t->bold;return c;}
static int bounded(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static void erase(struct CliTerminal *t,int first,int last)
{struct CliCell c=blank(t);int i;for(i=first;i<last;i++)t->cells[i]=c;}
static void scroll(struct CliTerminal *t)
{
 int line;
 if(t->history_count<CLI_TERM_HISTORY){line=(t->history_start+t->history_count)%CLI_TERM_HISTORY;t->history_count++;}
 else{line=t->history_start;t->history_start=(t->history_start+1)%CLI_TERM_HISTORY;t->discarded++;}
 memcpy(t->history+line*t->cols,t->cells,t->cols*sizeof(*t->cells));
 memmove(t->cells,t->cells+t->cols,(t->rows-1)*t->cols*sizeof(*t->cells));
 erase(t,(t->rows-1)*t->cols,t->rows*t->cols);
}
static void newline(struct CliTerminal *t)
{t->wrap_pending=0;if(++t->y>=t->rows){scroll(t);t->y=t->rows-1;}}
int cli_terminal_init(struct CliTerminal *t,int cols,int rows)
{
 memset(t,0,sizeof(*t));t->fg=7;t->bg=0;
 return cli_terminal_resize(t,cols,rows);
}
void cli_terminal_free(struct CliTerminal *t)
{free(t->cells);free(t->history);memset(t,0,sizeof(*t));}
int cli_terminal_resize(struct CliTerminal *t,int cols,int rows)
{
 struct CliCell *cells,*history,c=blank(t);int x,y,keep,offset,i,total,source;
 if(cols<1 || cols>CLI_TERM_MAX_COLS || rows<1 || rows>CLI_TERM_MAX_ROWS)return 0;
 if(t->cols==cols && t->rows==rows)return 1;
 cells=malloc(cols*rows*sizeof(*cells));history=malloc(cols*CLI_TERM_HISTORY*sizeof(*history));
 if(!cells || !history){free(cells);free(history);return 0;}
 for(i=0;i<cols*rows;i++)cells[i]=c;
 for(i=0;i<cols*CLI_TERM_HISTORY;i++)history[i]=c;
 /* Rows pushed off the top by a shorter viewport join bounded scrollback. */
 offset=t->y>=rows?t->y-rows+1:0;
 total=t->history_count+offset;keep=total>CLI_TERM_HISTORY?CLI_TERM_HISTORY:total;
 for(y=0;y<keep;y++){
  source=total-keep+y;
  for(x=0;x<cols && x<t->cols;x++)
   history[y*cols+x]=source<t->history_count?
    t->history[((t->history_start+source)%CLI_TERM_HISTORY)*t->cols+x]:
    t->cells[(source-t->history_count)*t->cols+x];
 }
 for(y=0;y<rows && y+offset<t->rows;y++)for(x=0;x<cols && x<t->cols;x++)
  cells[y*cols+x]=t->cells[(y+offset)*t->cols+x];
 free(t->cells);free(t->history);t->cells=cells;t->history=history;
 t->discarded+=total-keep;
 t->history_count=keep;t->history_start=0;t->cols=cols;t->rows=rows;
 t->x=bounded(t->x,0,cols-1);t->y=bounded(t->y-offset,0,rows-1);
 t->saved_x=bounded(t->saved_x,0,cols-1);t->saved_y=bounded(t->saved_y,0,rows-1);
 t->wrap_pending=0;t->revision++;return 1;
}
static int parameter(struct CliTerminal *t,int i,int fallback)
{return i>=t->param_count || !t->params[i]?fallback:t->params[i];}
static void csi(struct CliTerminal *t,unsigned char final)
{
 int n=parameter(t,0,1),i,p,at=t->y*t->cols+t->x;
 if(t->private_csi)return; /* e.g. cursor visibility; no terminal side effect */
 switch(final){
 case 'A':t->y=bounded(t->y-n,0,t->rows-1);break;
 case 'B':t->y=bounded(t->y+n,0,t->rows-1);break;
 case 'C':t->x=bounded(t->x+n,0,t->cols-1);break;
 case 'D':t->x=bounded(t->x-n,0,t->cols-1);break;
 case 'E':t->y=bounded(t->y+n,0,t->rows-1);t->x=0;break;
 case 'F':t->y=bounded(t->y-n,0,t->rows-1);t->x=0;break;
 case 'G':t->x=bounded(n-1,0,t->cols-1);break;
 case 'd':t->y=bounded(n-1,0,t->rows-1);break;
 case 'H':case 'f':t->y=bounded(n-1,0,t->rows-1);t->x=bounded(parameter(t,1,1)-1,0,t->cols-1);break;
 case 'J':
  p=t->params[0];if(p==0)erase(t,at,t->rows*t->cols);
  else if(p==1)erase(t,0,at+1);else if(p==2)erase(t,0,t->rows*t->cols);
  else if(p==3){t->history_count=0;t->history_start=0;}break;
 case 'K':
  p=t->params[0];if(p==0)erase(t,at,(t->y+1)*t->cols);
  else if(p==1)erase(t,t->y*t->cols,at+1);else if(p==2)erase(t,t->y*t->cols,(t->y+1)*t->cols);break;
 case 's':t->saved_x=t->x;t->saved_y=t->y;break;
 case 'u':t->x=t->saved_x;t->y=t->saved_y;break;
 case '@':
  n=bounded(n,1,t->cols-t->x);
  memmove(t->cells+at+n,t->cells+at,(t->cols-t->x-n)*sizeof(*t->cells));erase(t,at,at+n);break;
 case 'P':
  n=bounded(n,1,t->cols-t->x);
  memmove(t->cells+at,t->cells+at+n,(t->cols-t->x-n)*sizeof(*t->cells));erase(t,(t->y+1)*t->cols-n,(t->y+1)*t->cols);break;
 case 'X':erase(t,at,at+bounded(n,1,t->cols-t->x));break;
 case 'L':
  n=bounded(n,1,t->rows-t->y);
  memmove(t->cells+(t->y+n)*t->cols,t->cells+t->y*t->cols,(t->rows-t->y-n)*t->cols*sizeof(*t->cells));
  erase(t,t->y*t->cols,(t->y+n)*t->cols);break;
 case 'M':
  n=bounded(n,1,t->rows-t->y);
  memmove(t->cells+t->y*t->cols,t->cells+(t->y+n)*t->cols,(t->rows-t->y-n)*t->cols*sizeof(*t->cells));
  erase(t,(t->rows-n)*t->cols,t->rows*t->cols);break;
 case 'm':
  for(i=0;i<t->param_count;i++){
   p=t->params[i];
   if(!p){t->fg=7;t->bg=0;t->bold=0;}
   else if(p==1)t->bold=1;else if(p==22)t->bold=0;
   else if(p>=30 && p<=37)t->fg=p-30;else if(p>=90 && p<=97)t->fg=p-90+8;
   else if(p>=40 && p<=47)t->bg=p-40;else if(p>=100 && p<=107)t->bg=p-100+8;
   else if(p==39)t->fg=7;else if(p==49)t->bg=0;
  }break;
 }
 if(final!='m')t->wrap_pending=0;
}
static void begin_csi(struct CliTerminal *t)
{t->state=2;t->param_count=1;t->private_csi=0;memset(t->params,0,sizeof(t->params));}
void cli_terminal_feed(struct CliTerminal *t,const unsigned char *text,size_t size)
{
 size_t i;unsigned char ch;struct CliCell *cell;
 if(!t->cells || !text)return;
 for(i=0;i<size;i++){
  ch=text[i];
  if(t->state==3){if(ch==7)t->state=0;else if(ch==27)t->state=4;continue;}
  if(t->state==4){t->state=ch=='\\'?0:3;continue;}
  if(t->state==1){
   t->state=0;
   if(ch=='[')begin_csi(t);
   else if(ch==']' || ch=='P' || ch=='^' || ch=='_')t->state=3;
   else if(ch=='7'){t->saved_x=t->x;t->saved_y=t->y;}
   else if(ch=='8'){t->x=t->saved_x;t->y=t->saved_y;t->wrap_pending=0;}
   else if(ch=='D')newline(t);
   else if(ch=='E'){t->x=0;newline(t);}
   continue;
  }
  if(t->state==2){
   if(ch>='0' && ch<='9'){int *p=&t->params[t->param_count-1];*p=bounded(*p*10+ch-'0',0,9999);}
   else if(ch==';'){if(t->param_count<16)t->param_count++;else t->private_csi=1;}
   else if(ch=='?' || ch=='>' || ch=='!')t->private_csi=1;
   else if(ch>=0x40 && ch<=0x7e){csi(t,ch);t->state=0;}
   else if(ch==27)t->state=1;
   continue;
  }
  if(ch==27){t->state=1;continue;}if(ch==0x9b){begin_csi(t);continue;}
  if(ch=='\r'){t->x=0;t->wrap_pending=0;continue;}
  /* Amiga console output uses LF as newline (implicit carriage return). */
  if(ch=='\n'){t->x=0;newline(t);continue;}
  if(ch=='\b'){if(t->x)t->x--;t->wrap_pending=0;continue;}
  if(ch=='\t'){t->x=bounded((t->x+8)&~7,0,t->cols-1);continue;}
  if(ch=='\f'){erase(t,0,t->rows*t->cols);t->x=t->y=t->wrap_pending=0;continue;}
  if(ch<32 || ch==127)continue;
  if(t->wrap_pending){t->x=0;newline(t);}
  cell=&t->cells[t->y*t->cols+t->x];*cell=blank(t);cell->ch=ch;
  if(t->x==t->cols-1)t->wrap_pending=1;else t->x++;
 }
 if(size)t->revision++;
}
char *cli_terminal_display(const struct CliTerminal *t)
{
 static const char *colors[]={"202020","F08080","98D898","E8CC80","79AFFF","CE9FEF","80D8D8","E6EDF3",
  "888888","FFAAAA","B0FFB0","FFFFA0","A8CCFF","F0C0FF","B0FFFF","FFFFFF"};
 int line,x,last,pen=-1,next;const struct CliCell *cells;char *text,*w;
 size_t capacity=(size_t)(t->history_count+t->rows)*(t->cols*11+1)+1;
 if(!t->cells)return NULL;
 text=malloc(capacity);if(!text)return NULL;w=text;
 for(line=0;line<t->history_count+t->rows;line++){
  cells=line<t->history_count?t->history+((t->history_start+line)%CLI_TERM_HISTORY)*t->cols:t->cells+(line-t->history_count)*t->cols;
  last=t->cols;while(last>0 && cells[last-1].ch==' ')last--;
  for(x=0;x<last;x++){
   next=cells[x].fg;if(cells[x].bold && next<8)next+=8;
   /* Default black remains readable on the fixed black console background. */
   if(next==0)next=8;
   if(next!=pen){memcpy(w,"\033P[",3);w+=3;memcpy(w,colors[next],6);w+=6;*w++=']';pen=next;}
   *w++=(char)cells[x].ch;
  }
  if(line+1<t->history_count+t->rows){*w++='\n';pen=-1;}
 }
 *w=0;return text;
}

int cli_display_patch(const char *old,const char *next,struct CliPatch *p)
{
 size_t a=0,b=0,ae=strlen(old),be=strlen(next),end,i;int line=0;
 memset(p,0,sizeof(*p));
 if(!strcmp(old,next))return 0;
 /* Only keep complete lines: a colour prefix belongs to the whole line. */
 while(old[a] && next[b]){
  const char *nl=strchr(old+a,'\n');size_t n;
  if(!nl)break;n=(size_t)(nl-(old+a))+1;
  if(be-b<n || memcmp(old+a,next+b,n))break;
  a+=n;b+=n;line++;
 }
 p->start=a;p->first=line;
 while(ae>a && be>b){
  size_t as=ae,bs=be;
  /* Include a trailing newline with its preceding line. */
  if(as && old[as-1]=='\n')as--;
  if(bs && next[bs-1]=='\n')bs--;
  while(as>a && old[as-1]!='\n')as--;
  while(bs>b && next[bs-1]!='\n')bs--;
  if(ae-as!=be-bs || memcmp(old+as,next+bs,ae-as))break;
  ae=as;be=bs;
 }
 p->old_end=ae;p->new_end=be;p->last=line;
 for(i=a;i<ae;i++){
  if(old[i]=='\n'){p->last++;p->column=0;}
  else if(old[i]==27){
   end=i;while(end<ae && old[end]!=']')end++;i=end;
  }else p->column++;
 }
 return 1;
}
