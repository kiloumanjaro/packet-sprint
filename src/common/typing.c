#include "common/typing.h"

#include "common/config.h"

void typed_key(Typed *t, const char *sentence, char key)
{
    if (typed_done(t, sentence))
        return;
    if (key == KEY_BACKSPACE) {
        if (t->wrong > 0)
            t->wrong--;
        else if (t->correct > 0)
            t->correct--;
    } else if (key < ' ' || key > '~') {
        return;
    } else if (t->wrong == 0 && key == sentence[t->correct]) {
        t->correct++;
    } else if (t->wrong < MAX_WRONG) {
        t->wrong++;
    }
}

int typed_done(const Typed *t, const char *sentence)
{
    return t->wrong == 0 && sentence[t->correct] == '\0';
}
