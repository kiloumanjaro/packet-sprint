#include "client/term.h"

#include <signal.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

static struct termios saved;            /* the settings to put back */
static volatile sig_atomic_t raw_on;    /* raw mode active, saved is valid */

/* Called from atexit and from signal handlers: only async-signal-safe calls. */
void term_restore(void)
{
    if (!raw_on)
        return;
    raw_on = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
}

/* Restore, then die by the signal as before, so exit codes and shells behave. */
static void term_on_signal(int sig)
{
    term_restore();
    signal(sig, SIG_DFL);
    raise(sig);
}

int term_raw(void)
{
    static int installed;   /* atexit and signal handlers, registered once */
    struct termios t;

    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &t) != 0)
        return -1;
    if (!raw_on)
        saved = t;  /* a second call must not save raw settings as "original" */
    /* No cfmakeraw(): it would also drop ISIG (Ctrl-C) and OPOST ("\n"). */
    t.c_lflag &= ~(ECHO | ICANON);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &t) != 0)
        return -1;
    raw_on = 1;
    if (!installed) {
        installed = 1;
        atexit(term_restore);
        signal(SIGINT, term_on_signal);
        signal(SIGTERM, term_on_signal);
    }
    return 0;
}
