/* Native MUI input cues. A blinking cursor must never become clipboard text. */
#ifndef TERMIC_INPUT_CURSOR_H
#define TERMIC_INPUT_CURSOR_H

/* TextEditor.mcc reports the first position in pixels but returns line
 * counts for Entries and Visible. Compare like units, even after resize. */
static unsigned long terminal_bottom(unsigned long entries,unsigned long visible,
                                     unsigned long height)
{
    return entries>visible ? (entries-visible)*height : 0;
}

/* Geometry is in pixels, including TextEditor.mcc's Prop_First. */
static int terminal_caret(int col,int line,int cw,int ch,int first,int width,int height,
                          int *x,int *y)
{
    if(col<0 || line<0 || cw<1 || ch<2)return 0;
    *x=col*cw;
    *y=(line+1)*ch-first-2;
    return *x+cw<=width && *y>=0 && *y+2<=height;
}
#endif
