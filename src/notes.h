#ifndef NOTES_H
#define NOTES_H

#include <stddef.h>

#include "common.h"

struct note {
    float note;
    float start;
    float end;
};

/* parse_voice(dst, ...) initializes dst */
extern void parse_voice(struct vec *dst, const char *text,
                            double tick_per_bar);

#endif /* NOTES_H */
