/* Project defaults for tidy installations and older development fixtures. */
#ifndef TERMIC_INSTALL_LAYOUT_H
#define TERMIC_INSTALL_LAYOUT_H
#include <ctype.h>
#include <string.h>
static const char *termic_layout_project(const char *directory, int starter)
{
    const char *name = directory, *p, *expected = "program";
    for (p = directory; *p; p++)
        if (*p == '/' || *p == ':') name = p + 1;
    for (; *name && *expected; name++, expected++)
        if (tolower((unsigned char)*name) != *expected) break;
    if (!*name && !*expected)
        return starter ? "Termic:/Projects/Starter" : "Termic:/Projects";
    return starter ? "Termic:Project" : "Termic:Projects";
}
#ifndef TERMIC_LAYOUT_TEST
static const char *termic_default_project(int starter)
{
    char directory[384] = "";
#if defined(__AMIGA__) || defined(__VBCC__)
    NameFromLock(GetProgramDir(), directory, sizeof(directory));
#endif
    return termic_layout_project(directory, starter);
}
#endif
#endif
