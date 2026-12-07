/* Optional Pi Rust target. Sources live with the task; binaries stay on Pi. */
static Object *rust_window,*rust_note,*rust_create,*rust_status,*rust_build,*rust_test,*rust_run;
static char rust_root[PATH_SIZE];
static int rust_build_window(void)
{
    /* Set the persistent ID after first open, as for the main window. */
    rust_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Pi Rust",
        MUIA_Window_Width,480,MUIA_Window_Height,280,
        WindowContents,VGroup,
        Child,mui_viewport(VGroup,
            Child,label("Rust builds and runs on the Pi over A314."),
            Child,label("Create adds Cargo.toml and src/main.rs."),
            Child,label("Cargo.toml selects this task's Pi target."),
            Child,rust_create=button("Create Rust project in this task",PR_CREATE),
            Child,rust_status=button("Check Rust toolchain",PR_STATUS),
            Child,HGroup,MUIA_Group_Spacing,6,
                Child,rust_build=compact_button("Build Rust project",PR_BUILD,AI_BUILD,0),
                Child,rust_test=compact_button("Run Rust unit tests",PR_TEST,AI_DONE,0),
                Child,rust_run=compact_button("Run Rust program",PR_RUN,AI_RUN,0),Child,HVSpace,End,
            Child,label("One compiler job; cached dependencies."),
            Child,label("Output: Agent activity. Stop: task toolbar."),
            Child,label("Interactive programs: Pi console."),End),
        Child,rust_note=elastic_label("Select an idle task to create or build a Rust project."),
        Child,HGroup,Child,HVSpace,Child,button("Close",PR_CLOSE),End,End,End;
    if(!rust_window)return 0;DoMethod(app,OM_ADDMEMBER,rust_window);
    notify(rust_window,MUIA_Window_CloseRequest,TRUE,PR_CLOSE);
    notify(rust_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",PR_CLOSE);return 1;
}
static int rust_create_project(void)
{
    char pending[PATH_SIZE],path[PATH_SIZE],manifest[PATH_SIZE],src[PATH_SIZE],temp_src[PATH_SIZE];
    int promoted=0,ok=0;
    join(manifest,current,"Cargo.toml");join(src,current,"src");join(pending,current,".rust-new");
    if(exists(manifest) || exists(src) || exists(pending)) {
        set(rust_note,MUIA_Text_Contents,"Cargo.toml, src or .rust-new exists. Use a new task; no files replaced.");return 0;
    }
    if(!mkdir_safe(pending))goto done;
    join(temp_src,pending,"src");if(!mkdir_safe(temp_src))goto done;
    join(path,temp_src,"main.rs");
    if(!save_text(path,"fn greeting() -> &'static str { \"Hello from Termic on the Pi!\" }\n\nfn main() { println!(\"{}\", greeting()); }\n\n#[cfg(test)]\nmod tests {\n    #[test]\n    fn greeting_is_available() { assert!(super::greeting().contains(\"Termic\")); }\n}\n",1024))goto done;
    join(path,pending,"Cargo.toml");
    if(!save_text(path,"[package]\nname = \"termic_app\"\nversion = \"0.1.0\"\nedition = \"2021\"\n\n[dependencies]\n",512))goto done;
    if(!Rename((STRPTR)temp_src,(STRPTR)src))goto done;promoted=1;
    if(!Rename((STRPTR)path,(STRPTR)manifest))goto done;
    ok=1;
done:
    if(!ok && promoted)Rename((STRPTR)src,(STRPTR)temp_src);
    /* Remove only files created by this attempt. Never recursively delete. */
    join(path,pending,"src/main.rs");DeleteFile((STRPTR)path);
    join(path,pending,"src");DeleteFile((STRPTR)path);
    join(path,pending,"Cargo.toml");DeleteFile((STRPTR)path);DeleteFile((STRPTR)pending);
    set(rust_note,MUIA_Text_Contents,ok?"Created. Select src/main.rs in Files, then Build, Test or Run.":
        "Could not create the project. Check the drawer; existing sources were preserved.");
    if(ok)refresh_files();return ok;
}
static void rust_event(ULONG id)
{
    char path[PATH_SIZE],request[128];const char *operation;
    if(id==PR_CLOSE){set(rust_window,MUIA_Window_Open,FALSE);return;}
    if(id==PR_OPEN) {
        if(!save_current())return;strcpy(rust_root,current);
        set(rust_note,MUIA_Text_Contents,"Sources stay in this task. Cargo.toml selects the Pi Rust target.");
        set(pi_window,MUIA_Window_Open,FALSE);set(rust_window,MUIA_Window_Open,TRUE);
        if(value(rust_window,MUIA_Window_Open))set(rust_window,MUIA_Window_ID,MAKE_ID('T','R','S','T'));return;
    }
    if(strcmp(rust_root,current) || busy(current) || !save_current()) {
        set(rust_note,MUIA_Text_Contents,"Return to this idle task and reopen Pi Rust first.");return;
    }
    if(id==PR_CREATE){rust_create_project();return;}
    operation=id==PR_STATUS?"status":id==PR_BUILD?"build":id==PR_TEST?"test":"run";
    snprintf(request,sizeof(request),"{\"action\":\"rust\",\"options\":{\"operation\":\"%s\"}}",operation);
    join(path,current,".pi-request");
    if(save_text(path,request,128)){set(rust_window,MUIA_Window_Open,FALSE);launch("--pi-job",0);}
    else set(rust_note,MUIA_Text_Contents,"Cannot save the Rust job in this task.");
}
