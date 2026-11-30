#ifndef PROTOCOL_H
#define PROTOCOL_H

/* The message list is docs/PROTOCOL.md. Change that file and this code together. */

/* If line is the message called verb, returns its arguments ("" if it has none).
   Otherwise NULL. Argument spaces are kept, because in KEYS a space is a keystroke. */
const char *proto_args(const char *line, const char *verb);

/* 1 to MAX_NAME letters, digits, '_' or '-'. Anything else could carry terminal
   escape codes onto other players' screens. */
int name_valid(const char *name);

#endif
