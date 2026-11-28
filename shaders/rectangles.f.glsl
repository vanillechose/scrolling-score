#version 460 core

flat in float tick_start_out;
flat in float tick_end_out;
flat in float note_out;

flat in vec2  radius;
     in vec2  pos;

uniform float t;

out vec4 color;

#define RED   1.0
#define GREEN 0.0
#define BLUE  0.0

void main() {
    bool playing = tick_start_out < t && t <= tick_end_out;
    bool played  = tick_end_out < t;

    vec2 d      = abs(pos) - radius;
    bool inside = d.x < 0.0 && d.y < 0.0;

    if(played) {
        if(!inside)
            discard;

        float left = (tick_end_out - tick_start_out) * 4.0;
        float elapsed = t - tick_end_out;

        float c = min(left, elapsed) / left;

        color = vec4(RED - c, GREEN, BLUE, 1.0);
        return;
    }

    if(playing) {
        if(inside)
            discard;

        float c;

        float c1 = abs(d.x) / min(radius.x, radius.y);
        float c2 = abs(d.y) / min(radius.x, radius.y);

        if(d.x >= 0.0 && d.y <= 0.0)
            c = c1;
        else if(d.x <= 0.0 && d.y >= 0.0)
            c = c2;
        else
            c = max(c1, c2);

        float r = 1.0 - c;
        float g = 0.4 - c;
        float b = 0.4 - c;
        float a = 1.0;

        color = vec4(r, g, b, a);
        return;
    }

    if(!inside)
        discard;

    color = vec4(RED, GREEN, BLUE, 1.0);
}
