/* The GUI owns Ctrl-C through its Exec event loop. VBCC's default stdio
 * hook consumes it and calls exit(20), bypassing MUI/port/timer cleanup.
 * Leave the signal pending: Wait() handles it at a safe point, including
 * requests that arrive during startup, file reads or a save operation.
 * See the VBCC manual, "CTRL-C Handling" (14.4.4).
 * Include only in a GUI that implements cooperative Ctrl-C shutdown. */
#ifndef TERMIC_GUI_BREAK_H
#define TERMIC_GUI_BREAK_H
#ifdef __VBCC__
void _chkabort(void) { }
#endif
#endif
