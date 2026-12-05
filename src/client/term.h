#ifndef TERM_H
#define TERM_H

/* Raw mode: each key arrives without waiting for Enter. Ctrl-C and "\n" keep working. */

/* Returns 0, or -1 if stdin is not a terminal (the smoke tests use a pipe).
   Arranges for term_restore() to run on exit, Ctrl-C and SIGTERM, or the
   user's shell is left unusable. */
int  term_raw(void);
void term_restore(void);

#endif
