#version 460 core

in vec2  corner;
in float note;
in float tick_start;
in float tick_end;

uniform float t;
uniform vec2  viewport;

/* 160 ticks = semibreve (arbitrary) */
#define SEMIBREVE_TICKS 1820.0
/* semibreve = 0.30 units (value from smalin's 2013 BWV 542 video) */
#define SEMIBREVE_WIDTH 0.30

#define TICK_WIDTH (SEMIBREVE_WIDTH / SEMIBREVE_TICKS)

/* arbitrary values, A1 and Fis6 */
#define LOW_NOTE  33.0
#define HIGH_NOTE 102.0

#define NOTE_COUNT     (HIGH_NOTE - LOW_NOTE)
#define NOTE_THICKNESS (2.0 / NOTE_COUNT)

flat out float tick_start_out;
flat out float tick_end_out;
flat out float note_out;

flat out vec2  radius;
     out vec2  pos;

void main() {
    float tick_width = TICK_WIDTH * viewport.x;

    float x0 = 0.5 * viewport.x + (tick_start - t) * tick_width;
    float x1 = 0.5 * viewport.x + (tick_end   - t) * tick_width;

    float y0 = viewport.y * (note - LOW_NOTE) / NOTE_COUNT;
    float y1 = y0 + NOTE_THICKNESS * viewport.y;

    vec2 center = vec2(x0 + x1, y0 + y1) * 0.5;

    radius  = vec2(x1 - x0, y1 - y0) * 0.5;
    pos     = (2.0 * corner - 1.0) * (radius + min(radius.x, radius.y));

    gl_Position = vec4(2.0 * (center + pos) / viewport - 1.0, 0.0, 1.0);

    tick_start_out = tick_start;
    tick_end_out   = tick_end;
    note_out       = note;
}
