#ifndef TERM_H
#define TERM_H

/* TODO(M3): raw mode, so each key arrives without waiting for Enter. */

/* Returns 0, or -1 if stdin is not a terminal. Must also arrange for term_restore()
   to run on exit, Ctrl-C and SIGTERM, or the user's shell is left unusable. */
int  term_raw(void);
void term_restore(void);

#endif
