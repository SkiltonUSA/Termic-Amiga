/* Isolated acceptance client. Run from the fixture drawer. Link with
 * profiles.c, workspace.c and vendor/cJSON.c. Never use live preferences. */
#define TERMIC_ENV "fixture-"
#define TERMIC_CONFIG ""
#define SCHEDULE_PORT "Termic.Schedule.Test.1"
#include "../files.c"
#include "../mcp.c"
