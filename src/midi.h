#ifndef MIDI_H
#define MIDI_H

enum  {
    NOTE_OFF         = 0x08,
    NOTE_ON          = 0x09,
    AFTER_TOUCH      = 0x0A,
    CONTROL_CHANGE   = 0x0B,
    PROGRAM_CHANGE   = 0x0C,
    CHANNEL_PRESSURE = 0x0D,
    PITCH_CHANGE     = 0x0E,
};

typedef void midi_event_callback(unsigned type,
                                 unsigned delta,
                                 unsigned track,
                                 unsigned channel,
                                 unsigned note,
                                 unsigned velocity,
                                 void *data);

extern void read_midi(const char *bytes, midi_event_callback *cb, void *data);

#endif /* MIDI_H */
