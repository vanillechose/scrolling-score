#version 460 core

flat in float tick_start_out;
flat in float tick_end_out;
flat in float note_out;

flat in vec2  radius;
     in vec2  pos;

uniform float t;

out vec4 color;

void main() {
    bool playing = tick_start_out < t && t <= tick_end_out;

    /*
    vec2 inner_radius = radius - 0.5 * min(radius.x, radius.y);
    vec2 d = abs(pos) - inner_radius;

    bool inside = d.x < 0.0 && d.y < 0.0;

    if(inside) {
        if(playing)
            discard;
        color = vec4(0.5, 0.0, 0.0, 0.5);
    }

    float c;

    float c1 = d.x / (radius.x - inner_radius.x);
    float c2 = d.y / (radius.y - inner_radius.y);

    if(d.x >= 0.0 && d.y < 0.0)
        c = c1;
    else if(d.x < 0.0 && d.y >= 0.0)
        c = c2;
    else
        c = max(c1, c2);
    */

    float r = 1.0;
    float g = playing ? 1.0 : 0.0;
    float b = playing ? 1.0 : 0.0;
    float a = 1.0;

    color = vec4(r, g, b, a);
}
