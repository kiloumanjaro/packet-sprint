#ifndef TYPING_H
#define TYPING_H

#define KEY_BACKSPACE 8

/* Where one player is in the sentence. The client uses this to draw instantly and
   the server uses it to decide the race, so both always follow the same rule. */
typedef struct {
    int correct;    /* characters typed correctly from the start */
    int wrong;      /* mistakes after that, which must be backspaced */
} Typed;

/* Applies one keystroke. A wrong key blocks progress until it is backspaced. */
void typed_key(Typed *t, const char *sentence, char key);

int typed_done(const Typed *t, const char *sentence);

#endif
