/* Private workspace control signal. Ctrl-C is interpreted by runtimes and
 * libraries during startup; an external close request must wait for our own
 * event loop instead. Keep the public port alive through cleanup. */
#ifndef TERMIC_GUI_CONTROL_H
#define TERMIC_GUI_CONTROL_H
#include <dos/dos.h>
#define TERMIC_GUI_CLOSE_SIGNAL SIGBREAKF_CTRL_F
#endif
