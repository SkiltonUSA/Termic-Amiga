#include <assert.h>
#include "../svg_preview.h"
#include <stdio.h>

static void html_cases(void)
{
    const char *input="<!doctype html><head><title>skip</title></head>"
        "<h1 title='2 > 1'>A &amp; B</h1><p>One  <b>two</b><br>3</p>"
        "<!--skip--><script>if(a<b)skip()</script><style>skip</style>"
        "<ul><li>First</li><li>Second</li></ul><pre>  x\n  y</pre>"
        "<a href='file:///skip'>Text only</a>&lt;&#65;&#x42;\033&#27;";
    char *v=html_preview(input);
    assert(v && !strstr(v,"skip") && strstr(v,"A & B\nOne two\n3"));
    assert(strstr(v,"- First\n - Second") && strstr(v,"  x\n  y"));
    assert(strstr(v,"Text only<AB  "));free(v);
    v=html_preview("2 < 5<!-- unfinished");
    assert(v && !strcmp(v,"2 < 5"));free(v);
    v=html_preview("&#123456789123456789;\033P[123456]<iframe>private</iframe>");
    assert(v && !strchr(v,27) && !strstr(v,"private"));free(v);
}
static void svg_cases(void)
{
    const char *shape="<svg viewBox='0 0 300 200'><g fill='#456'>"
        "<rect width='300' height='200'/><circle cx='150' cy='100' r='20.5' fill='#ff0000'/>"
        "<path d='M 0 0 h 60 v 50 Z' fill='blue'/></g></svg>";
    struct SvgImage *im=svg_preview(shape);
    assert(im && !im->partial && im->width==384 && im->height==256);
    assert(im->rgb[im->pixels[120][200]]==0xff0000);
    assert(im->rgb[im->pixels[12][40]]==0xff);
    assert(im->rgb[im->pixels[200][30]]==0x445566);
    free(im);
    im=svg_preview("<svg width='80px' height='160'><defs><rect width='80' height='160'/></defs>"
        "<image href='file:///no'/><path fill='none' stroke='green' d='M0 0 C0 10,10 40,50 50'/>"
        "<polygon points='10,20 20,30 30,40' fill='none'/></svg>");
    assert(im && im->partial && im->width==128 && im->pixels[0][0]!=0 && im->pixels[110][10]==0);free(im);
    assert(!svg_preview("<svg viewBox='0 0 0 100'><rect width='40' height='10'/></svg>"));
    assert(!svg_preview("<svg><script><rect width='4' height='1'/></script></svg>"));
    assert(!svg_preview("<svg><path d='M0 1 L'/></svg>"));
    assert(!svg_preview("<svg><circle r='999999999'/></svg>"));
    im=svg_preview("<svg viewBox='-32767 0 1 1'><line x1='-32767' y1='-32767' x2='32767' y2='32767' stroke='#000'/></svg>");
    assert(im);free(im);
}
int main(void)
{
    char input[32770];
    int i;
    html_cases();svg_cases();
    for(i=0;i<32768;i+=4)memcpy(input+i,"<h1>",4);
    input[32768]=0;assert(!html_preview(input));
    input[32768]='X';input[32769]=0;
    assert(!html_preview(input) && !svg_preview(input));
    return 0;
}
