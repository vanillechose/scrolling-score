#include <stdio.h>
#include <string.h>

#include "common.h"
#include "midi.h"

static unsigned read8(const char **pos) {
    unsigned ret = 0;

    ret |= (*pos)[0] & 0xFF;

    *pos += 1;

    return ret;
}

static unsigned read16(const char **pos) {
    unsigned ret = 0;

    ret |= ((*pos)[0] & 0xFF) << 8;
    ret |= ((*pos)[1] & 0xFF);

    *pos += 2;

    return ret;
}

static unsigned read32(const char **pos) {
    unsigned ret = 0;

    ret |= ((*pos)[0] & 0xFF) << 24;
    ret |= ((*pos)[1] & 0xFF) << 16;
    ret |= ((*pos)[2] & 0xFF) << 8;
    ret |= ((*pos)[3] & 0xFF);

    *pos += 4;

    return ret;
}

static unsigned read_vlq(const char **pos) {
    unsigned ret = 0;

    do {
        ret <<= 7;
        ret |= (**pos & 0x7F);
        *pos += 1;
    } while((*pos)[-1] & 0x80);

    return ret;
}

extern void read_midi(const char *bytes, midi_event_callback *cb, void *data) {
    const char *it = bytes;

    if(strncmp(it, "MThd", 4))
        die("midi: malformed midi file (header)");

    it += 8;
    unsigned format = read16(&it);
    unsigned track_count = read16(&it);
    it += 2; /* skip division */

    if(format == 2)
        die("midi: unsupported midi type (%u)", format);

    for(size_t i = 0; i < track_count; i += 1) {
        if(strncmp(it, "MTrk", 4))
            die("midi: malformed midi file (track header %lu)", i);

        it += 4;
        unsigned len = read32(&it);

        if(len == 0)
            die("midi: empty track (track %lu)", i);

        const char *end = &it[len];
        unsigned status = 0;

        while(it < end) {
            unsigned delta    = read_vlq(&it);
            unsigned type     = read8(&it);
            unsigned note     = 0;
            unsigned velocity = 0;

            if(type >= 0xF0 && type <= 0xF7) {
                unsigned len = read_vlq(&it);
                it += len;
                continue;
            }
            if(type == 0xFF) {
                it += 1; /* skip type */
                unsigned len = read_vlq(&it);
                it += len;
                continue;
            }

            if((type & 0x80) == 0) {
                note = type;
                type = status;
            } else {
                note = read8(&it);
                status = type;
            }
            
            unsigned channel = type & 0x0F;
            type = (type >> 4) & 0x0F;

            if(type != PROGRAM_CHANGE && type != CHANNEL_PRESSURE)
                velocity = read8(&it);

            if(type == NOTE_ON && velocity == 0)
                type = NOTE_OFF;
            
            cb(type, delta, i, channel, note, velocity, data);
        }
    }
}
