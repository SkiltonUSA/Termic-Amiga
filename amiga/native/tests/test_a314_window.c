/* Read-only MUI smoke test with the installed worker. */
#define main termic_workspace_main
#include "../gui.c"
#undef main

int main(void)
{
    int i,rc=20;
    ULONG id,signals;
    ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    MUIMasterBase=OpenLibrary("muimaster.library",21);
    IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
    GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);
    if (!MUIMasterBase || !IntuitionBase || !GfxBase) goto finish;
    app=ApplicationObject,MUIA_Application_Title,"Termic network test",
        MUIA_Application_Base,"TERMICA314TEST",End;
    if (!app || !a314_build()) goto finish;
    a314_event(AN_OPEN);
    if (!value(an_window,MUIA_Window_Open) || !*an_reply) goto finish;
    for (i=0;i<100 && *an_reply;i++) {
        while ((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0)
            if (id==AN_CLOSE) a314_event(id);
        if (!(i%5)) a314_poll();
        Delay(5);
    }
    printf("%s %s\n",(char *)value(an_address,MUIA_Text_Contents),an_help);
    if (*an_reply || value(an_refresh,MUIA_Disabled) || !strcmp(an_help,"Checking Roadshow...") ||
        !strncmp(an_help,"No reply",8)) goto finish;
    a314_display(A314_BUSY,"192.168.2.2","In use.");
    if (!value(an_stop,MUIA_Disabled) || !value(an_start,MUIA_Disabled)) goto finish;
    a314_display(A314_ON,"192.168.2.2","Online.");
    if (value(an_stop,MUIA_Disabled) || !value(an_start,MUIA_Disabled)) goto finish;
    a314_display(A314_OFF,"","Ready to start.");
    if (!value(an_stop,MUIA_Disabled) || value(an_start,MUIA_Disabled)) goto finish;
    a314_event(AN_CLOSE);
    if (!value(an_window,MUIA_Window_Open)) rc=0;
finish:
    if (app) MUI_DisposeObject(app);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (MUIMasterBase) CloseLibrary(MUIMasterBase);
    puts(rc?"FAIL A314 Network":"PASS A314 Network");
    return rc;
}
