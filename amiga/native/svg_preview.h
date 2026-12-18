/* Small static SVG renderer for the TF4060. Rasterise once per preview.
 * Bounded geometry, colour table and work. Never call a browser or datatype. */
#ifndef TERMIC_SVG_PREVIEW_H
#define TERMIC_SVG_PREVIEW_H
#include "markup_preview.h"
#define SV_WIDTH 384
#define SV_HEIGHT 256
#define SV_POINTS 256
#define SV_COLOURS 32
struct SvgImage {
    unsigned char pixels[SV_HEIGHT][SV_WIDTH];
    unsigned long rgb[SV_COLOURS];
    int colours,width,height,partial;
};
struct SvPoint { int x,y; };
struct SvPaint {int fill,stroke;};
struct SvParser {
    struct SvgImage *image;
    struct SvPoint points[SV_POINTS];
    int cuts[SV_POINTS];
    int count,x,y,w,h,work;
};

static const char *sv_attr(const struct MarkupTag *t,const char *key)
{
    const char *s=t->attrs,*end=t->end,*k,*val;
    size_t n=strlen(key);
    char quote;
    while(s<end){
        while(s<end && mp_space(*s))s++;
        k=s;
        while(s<end && !mp_space(*s) && *s!='=')s++;
        if(s==k)break;
        while(s<end && mp_space(*s))s++;
        if(s==end || *s!='=')break;
        s++;
        while(s<end && mp_space(*s))s++;
        if(s==end || (*s!='"' && *s!='\''))break;
        quote=*s++;val=s;
        while(s<end && *s!=quote)s++;
        if(s==end)break;
        if(!strncmp(k,key,n) && (k[n]=='=' || mp_space(k[n])))return val;
        s++;
    }
    return NULL;
}
static const char *sv_skip(const char *p)
{while(mp_space(*p) || *p==',')p++;return p;}
/* Sixteenths of a user unit. Bounds keep projection in signed 32-bit range. */
static int sv_number(const char **cursor,int *value)
{
    const char *p=sv_skip(*cursor);
    int sign=1,n=0,frac=0,div=1,digits=0;
    if(*p=='-' || *p=='+'){if(*p=='-')sign=-1;p++;}
    while(isdigit((unsigned char)*p)){
        n=10*n+*p++-'0';digits=1;if(n>32767)return 0;
    }
    if(*p=='.'){
        p++;
        while(isdigit((unsigned char)*p)){
            if(div<10000){frac=frac*10+*p-'0';div*=10;}
            p++;digits=1;
        }
    }
    if(!digits)return 0;
    *value=sign*(n*16+(frac*16+div/2)/div);*cursor=p;return 1;
}
static int sv_unit(const struct MarkupTag *t,const char *key,int def)
{
    const char *p=sv_attr(t,key);int v;
    if(!p)return def;
    if(!sv_number(&p,&v))return def;
    if(!strncmp(p,"px",2))p+=2;
    return *p=='"' || *p=='\''?v:def;
}
static int sv_colour(struct SvgImage *im,const char *s,int fallback)
{
    static const char *names[]={"white","black","red","green","blue","yellow","orange","cyan","magenta","gray","purple","navy",NULL};
    static const unsigned long colours[]={0xffffff,0,0xff0000,0x008000,0x0000ff,0xffff00,0xffa500,0x00ffff,0xff00ff,0x808080,0x800080,0x000080};
    unsigned long c=0;int i,n=0,d;
    if(!s)return fallback;
    while(s[n] && s[n]!='"' && s[n]!='\'')n++;
    if(n==4 && !strncmp(s,"none",4))return -1;
    if(*s=='#' && (n==4 || n==7)){
        for(i=1;i<n;i++){
            d=tolower((unsigned char)s[i]);
            if(!isxdigit(d))goto unknown;
            d=isdigit(d)?d-'0':d-'a'+10;
            c=n==4?c*256+17*d:c*16+d;
        }
    }else{
        for(i=0;names[i];i++)if((int)strlen(names[i])==n && !strncmp(names[i],s,n))break;
        if(!names[i])goto unknown;
        c=colours[i];
    }
    for(i=0;i<im->colours;i++)if(im->rgb[i]==c)return i;
    if(i<SV_COLOURS){im->rgb[im->colours++]=c;return i;}
unknown:
    im->partial=1;return fallback;
}
static int sv_clamp(int n,int max){return n<0?0:n>max?max:n;}
static int sv_point(struct SvParser *r,int x,int y)
{
    struct SvPoint *p;
    if(r->count==SV_POINTS || x>2000000 || x< -2000000 || y>2000000 || y< -2000000)return 0;
    p=&r->points[r->count++];
    p->x=sv_clamp((x-r->x)*r->image->width/r->w+1024,2048)-1024;
    p->y=sv_clamp((y-r->y)*r->image->height/r->h+1024,2048)-1024;
    return 1;
}
static void sv_line(struct SvgImage *im,struct SvPoint a,struct SvPoint b,int pen)
{
    int x=b.x-a.x,y=b.y-a.y,steps=abs(x)>abs(y)?abs(x):abs(y),i,px,py;
    if(!steps)steps=1;
    for(i=0;i<=steps;i++){
        px=a.x+i*x/steps;py=a.y+i*y/steps;
        if(px>=0 && px<im->width && py>=0 && py<im->height)im->pixels[py][px]=(unsigned char)pen;
    }
}
static int sv_draw(struct SvParser *r,struct SvPaint paint,int closed)
{
    struct SvgImage *im=r->image;
    struct SvPoint a,b;
    int x,y,i,j,n,l,h,top=im->height,bottom=0;
    if(r->count<2)return 0;
    for(i=0;i<r->count;i++){
        y=r->points[i].y;if(y<top)top=y;if(y>bottom)bottom=y;
    }
    top=sv_clamp(top,im->height);bottom=sv_clamp(bottom,im->height);
    r->work-=r->count*(bottom-top+1);
    if(paint.stroke>=0)r->work-=r->count*128;
    if(r->work<0)return 0;
    /* Half-open scanline edges count shared vertices only once. */
    if(paint.fill>=0)for(y=top;y<bottom;y++){
        n=0;a=r->points[r->count-1];
        for(i=0;i<r->count;i++){
            b=r->points[i];
            if((a.y<=y && b.y>y) || (b.y<=y && a.y>y)){
                x=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
                for(j=n;j && r->cuts[j-1]>x;j--){
                    if(--r->work<0)return 0;
                    r->cuts[j]=r->cuts[j-1];
                }
                r->cuts[j]=x;n++;
            }
            a=b;
        }
        for(i=1;i<n;i+=2){
            l=sv_clamp(r->cuts[i-1],im->width);h=sv_clamp(r->cuts[i],im->width);
            if(h>l)memset(im->pixels[y]+l,paint.fill,h-l);
        }
    }
    if(paint.stroke>=0){
        for(i=1;i<r->count;i++)sv_line(im,r->points[i-1],r->points[i],paint.stroke);
        if(closed)sv_line(im,r->points[r->count-1],r->points[0],paint.stroke);
    }
    return 1;
}
static int sv_curve(int a,int b,int c,int d,int i)
{
    int k=8-i;
    return (k*k*k*a+3*k*k*i*b+3*k*i*i*c+i*i*i*d)/512;
}
static int sv_path(struct SvParser *r,const char *p,struct SvPaint paint,int path,int closed)
{
    int x=0,y=0,v[6],i,n,rel,op=0,cmd=path?0:'L';
    if(!p)return 0;
    for(;;){
        p=sv_skip(p);
        if(*p=='"' || *p=='\'' || !*p)break;
        if(path && isalpha((unsigned char)*p))cmd=*p++;
        op=toupper(cmd);rel=islower(cmd);
        if(op=='Z'){closed=1;cmd=0;continue;}
        if(op=='M' && r->count){
            if(!sv_draw(r,paint,closed))return 0;
            r->image->partial=1;r->count=0;closed=0;
        }
        if(op=='H' || op=='V')n=1;
        else if(op=='M' || op=='L')n=2;
        else if(op=='C')n=6;
        else return 0;
        for(i=0;i<n;i++){
            if(!sv_number(&p,&v[i]))return 0;
            if(rel)v[i]+=(i%2 || op=='V')?y:x;
            if(abs(v[i])>2000000)return 0;
        }
        if(op=='C')for(i=1;i<8;i++)
            if(!sv_point(r,sv_curve(x,v[0],v[2],v[4],i),sv_curve(y,v[1],v[3],v[5],i)))return 0;
        if(op=='H')x=v[0];
        else if(op=='V')y=v[0];
        else{x=v[n-2];y=v[n-1];}
        if(!sv_point(r,x,y))return 0;
        if(op=='M')cmd=rel?'l':'L';
    }
    return sv_draw(r,paint,closed);
}
static int sv_shape(struct SvParser *r,const struct MarkupTag *t,struct SvPaint paint)
{
    static const int sine[]={0,200,392,569,724,851,946,1004,1024,1004,946,851,724,569,392,200,
                             0,-200,-392,-569,-724,-851,-946,-1004,-1024,-1004,-946,-851,-724,-569,-392,-200};
    int x,y,w,h,i;
    const char *s=t->name;
    r->count=0;
    if(!strcmp(s,"rect")){
        x=sv_unit(t,"x",0);y=sv_unit(t,"y",0);
        w=sv_unit(t,"width",0);h=sv_unit(t,"height",0);
        if(w<=0 || h<=0)return 0;
        sv_point(r,x,y);sv_point(r,x+w,y);sv_point(r,x+w,y+h);sv_point(r,x,y+h);
    }else if(!strcmp(s,"circle") || !strcmp(s,"ellipse")){
        x=sv_unit(t,"cx",0);y=sv_unit(t,"cy",0);
        w=sv_unit(t,*s=='c'?"r":"rx",0);h=*s=='c'?w:sv_unit(t,"ry",0);
        if(w<=0 || h<=0)return 0;
        for(i=0;i<32;i++)sv_point(r,x+w*sine[(i+8)%32]/1024,y+h*sine[i]/1024);
    }else if(!strcmp(s,"line")){
        sv_point(r,sv_unit(t,"x1",0),sv_unit(t,"y1",0));
        sv_point(r,sv_unit(t,"x2",0),sv_unit(t,"y2",0));
        return sv_draw(r,paint,0);
    }else if(!strcmp(s,"polygon") || !strcmp(s,"polyline"))
        return sv_path(r,sv_attr(t,"points"),paint,0,!strcmp(s,"polygon"));
    else if(!strcmp(s,"path"))return sv_path(r,sv_attr(t,"d"),paint,1,0);
    else return 0;
    return sv_draw(r,paint,1);
}
static int sv_viewbox(struct SvParser *r,const struct MarkupTag *t)
{
    const char *p=sv_attr(t,"viewBox");
    if(p){
        if(!sv_number(&p,&r->x) || !sv_number(&p,&r->y) ||
           !sv_number(&p,&r->w) || !sv_number(&p,&r->h))return 0;
    }else{
        r->w=sv_unit(t,"width",300*16);r->h=sv_unit(t,"height",150*16);
    }
    if(r->w<=0 || r->h<=0)return 0;
    r->image->width=sv_clamp(SV_HEIGHT*r->w/r->h,SV_WIDTH);
    r->image->height=sv_clamp(SV_WIDTH*r->h/r->w,SV_HEIGHT);
    return r->image->width && r->image->height;
}
static struct SvgImage *svg_preview(const char *p)
{
    struct MarkupTag t;
    struct SvPaint stack[16],paint={1,-1};
    int depth=0,hidden=0,root=0,drawn=0,tags=0;
    struct SvParser *r;
    struct SvgImage *im;
    if(strlen(p)>32768)return NULL;
    r=calloc(1,sizeof(*r));if(!r)return NULL;
    im=calloc(1,sizeof(*im));if(!im){free(r);return NULL;}
    im->rgb[0]=0xffffff;im->colours=2;
    r->image=im;r->work=320000;
    while((p=strchr(p,'<'))!=NULL){
        p=mp_tag(p,&t);
        if(!p || ++tags>512 || r->work<0){im->partial=1;break;}
        if(!*t.name || *t.name=='?' || *t.name=='!')continue;
        if(hidden){
            if(t.close)hidden--;else if(!t.empty)hidden++;
            continue;
        }
        if(t.close){
            if(!strcmp(t.name,"svg"))break;
            if(!strcmp(t.name,"g") && depth)depth--;
            continue;
        }
        if(!root){
            if(strcmp(t.name,"svg") || !sv_viewbox(r,&t))break;
            root=1;
        }else if(!strcmp(t.name,"svg")){im->partial=1;break;}
        if(depth)paint=stack[depth-1];
        paint.fill=sv_colour(im,sv_attr(&t,"fill"),paint.fill);
        paint.stroke=sv_colour(im,sv_attr(&t,"stroke"),paint.stroke);
        if(sv_attr(&t,"transform") || sv_attr(&t,"style") || sv_attr(&t,"opacity") ||
           sv_attr(&t,"stroke-width") || sv_attr(&t,"class") || sv_attr(&t,"clip-path"))im->partial=1;
        if(!strcmp(t.name,"g") || !strcmp(t.name,"svg")){
            if(depth==16){im->partial=1;break;}
            if(!t.empty)stack[depth++]=paint;
        }else{
            if(sv_shape(r,&t,paint))drawn++;
            else if(strcmp(t.name,"title") && strcmp(t.name,"desc"))im->partial=1;
            hidden=!t.empty;
        }
    }
    free(r);
    if(!drawn){free(im);return NULL;}
    return im;
}
#endif
