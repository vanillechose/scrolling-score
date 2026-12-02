#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/stat.h>

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "common.h"
#include "midi.h"
#include "notes.h"

static struct config {
    size_t width;
    size_t height;

    size_t bpm;
    size_t tick_per_beat;

    size_t      fps;
    size_t      tick_offset;
    const char *output;
} config;

static struct note *load_notes_from_file(const char *pathname, size_t *count) {
    char *text = slurp(pathname);

    struct vec notes;

    parse_voice(&notes, text, config.tick_per_beat * config.tick_per_beat);
    *count = notes.len;

    free(text);

    return notes.alloc;
}

struct midi_state {
    unsigned track;
    unsigned channel;

    float tick;
    float notes_start[128]; /* associates each note with its starting tick */
    char  notes_state[128];

    struct vec sink;
};

static void load_notes_from_midi_event_callback(unsigned type,
                                                unsigned delta,
                                                unsigned track,
                                                unsigned channel,
                                                unsigned note,
                                                unsigned,
                                                void *data) {
    struct midi_state *state = data;

    if(track != state->track || channel != state->channel)
        return;
    if(type != NOTE_ON && type != NOTE_OFF)
        return;

    state->tick += delta;

    if(note >= 128)
        die("load notes from midi: note >= 128");

    if(type == NOTE_ON && !state->notes_state[note]) {
        state->notes_state[note] = true;
        state->notes_start[note] = state->tick;

        return;
    }
    if(type == NOTE_OFF && state->notes_state[note]) {
        struct note n = {
            .note  = note,
            .start = state->notes_start[note],
            .end   = state->tick,
        };

        vec_push(&state->sink, &n);

        state->notes_state[note] = false;

        return;
    }

    if(type == NOTE_ON && state->notes_state[note])
        die("load notes from midi: received note on while note is active");
    if(type == NOTE_OFF && !state->notes_state[note])
        die("load notes from midi: received note off while note is inactive");

    return;
}

static struct note *load_notes_from_midi(const char *pathname, size_t *count,
                                            int track, int channel) {
    say("loading notes from '%s' (track %d, channel %d)", pathname, track,
            channel);
    char *bytes = slurp(pathname);

    struct midi_state state = {
        .track   = track,
        .channel = channel,
        .sink    = vec_of(struct note),
    };

    read_midi(bytes, load_notes_from_midi_event_callback, &state);
    *count = state.sink.len;

    say("loaded %lu notes", *count);

    free(bytes);

    return state.sink.alloc;
}

static struct {
    enum {
        SCORE_STOP,
        SCORE_PLAYING,
        SCORE_RENDER,
    } state;

    GLfloat current_tick;

    FILE *render_sink;
} score;

static void reset_score() {
    score.state        = SCORE_STOP;
}

static void play_score() {
    score.state        = SCORE_PLAYING;
    score.current_tick = 0.0f;

    glfwSetTime(0.0);
}

static void error_callback(int code, const char *msg) {
    die("(glfw code %d) %s", code, msg);
}

static void framebuffer_size_callback(GLFWwindow *, int w, int h) {
    glViewport(0, 0, w, h);
}

static bool should_reload_shaders = false;

static void key_callback(GLFWwindow *window, int key, int, int action, int) {
    if(action == GLFW_RELEASE)
        return;

    if(score.state == SCORE_RENDER)
        return;

    switch(key) {
        case GLFW_KEY_ESCAPE:
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            break;
        case GLFW_KEY_LEFT:
            if(score.state != SCORE_PLAYING)
                score.current_tick -= config.tick_per_beat / 2.0;
            break;
        case GLFW_KEY_RIGHT:
            if(score.state != SCORE_PLAYING)
                score.current_tick += config.tick_per_beat / 2.0;
            break;
        case GLFW_KEY_F5:
            score.state = SCORE_RENDER;
            break;
        case GLFW_KEY_P:
            if(score.state != SCORE_PLAYING)
                play_score();
            break;
        case GLFW_KEY_R:
            should_reload_shaders = true;
            reset_score();
            break;
    }
}

static GLuint make_shader(const char *pathname, GLuint shader_type) {
    GLint         lens[1];
    GLchar const* sources[1];

    sources[0] = slurp(pathname);
    lens[0]    = strlen(sources[0]);

    GLuint shader = glCreateShader(shader_type);
    glShaderSource(shader, 1, sources, lens);
    glCompileShader(shader);

    GLint ret;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ret);
    if(ret != GL_TRUE) {
        GLint length;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);

        char *log = xmalloc(length);
        glGetShaderInfoLog(shader, length, &length, log);

        die("could not load gl shader %s:\n%s", pathname, log);
    }

    free((void *)sources[0]);

    return shader;
}

#define CORNER_LOCATION       0
#define NOTE_LOCATION         1
#define TICK_START_LOCATION   2
#define TICK_END_LOCATION     3

static GLuint make_program(const char *shader_name) {
    char *vshader_name = concat("shaders/", shader_name, ".v.glsl", NULL);
    char *fshader_name = concat("shaders/", shader_name, ".f.glsl", NULL);

    GLuint vshader = make_shader(vshader_name, GL_VERTEX_SHADER);
    GLuint fshader = make_shader(fshader_name, GL_FRAGMENT_SHADER);

    free(vshader_name);
    free(fshader_name);

    GLuint program = glCreateProgram();

    glAttachShader(program, vshader);
    glAttachShader(program, fshader);

    glBindAttribLocation(program, CORNER_LOCATION,     "corner");
    glBindAttribLocation(program, NOTE_LOCATION,       "note");
    glBindAttribLocation(program, TICK_START_LOCATION, "tick_start");
    glBindAttribLocation(program, TICK_END_LOCATION,   "tick_end");

    glLinkProgram(program);

    GLint ret;
    glGetProgramiv(program, GL_LINK_STATUS, &ret);
    if(ret != GL_TRUE) {
        GLint len;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);

        char *log = xmalloc(len);
        glGetProgramInfoLog(program, len, &len, log);

        if(!should_reload_shaders)
            die("could not link program %s:\n%s", shader_name, log);
        return 0;
    }

    glDetachShader(program, vshader);
    glDetachShader(program, fshader);

    glDeleteShader(vshader);
    glDeleteShader(fshader);

    return program;
}

static void configure_notes_vao(GLuint vao, GLuint notes_binding_index) {
    glVertexArrayBindingDivisor(vao, notes_binding_index, 1);

    glEnableVertexArrayAttrib(vao, NOTE_LOCATION);
    glVertexArrayAttribFormat(vao, NOTE_LOCATION, 1, GL_FLOAT, GL_FALSE,
            offsetof(struct note, note));
    glVertexArrayAttribBinding(vao, NOTE_LOCATION, notes_binding_index);

    glEnableVertexArrayAttrib(vao, TICK_START_LOCATION);
    glVertexArrayAttribFormat(vao, TICK_START_LOCATION, 1, GL_FLOAT, GL_FALSE,
            offsetof(struct note, start));
    glVertexArrayAttribBinding(vao, TICK_START_LOCATION, notes_binding_index);

    glEnableVertexArrayAttrib(vao, TICK_END_LOCATION);
    glVertexArrayAttribFormat(vao, TICK_END_LOCATION, 1, GL_FLOAT, GL_FALSE,
            offsetof(struct note, end));
    glVertexArrayAttribBinding(vao, TICK_END_LOCATION, notes_binding_index);
}

struct voice_gl {
    GLuint  vao;
    GLuint  vbos[2];
    GLuint  program;

    GLuint  note_count;
    GLuint  vertex_count;

    GLfloat end_tick;

    const char *shader_name;
};

static void reload_voice_shader(struct voice_gl *voice) {
    GLuint new_program = make_program(voice->shader_name);

    if(new_program) {
        glDeleteProgram(voice->program);

        voice->program = new_program;
    }
}

static void make_voice_gl(struct voice_gl *dst, struct note *notes,
                            size_t note_count, const char *shader_name) {
    static const GLfloat vertices[][2] = {
        { 0.0f, 0.0f },
        { 1.0f, 0.0f },
        { 1.0f, 1.0f },
        { 1.0f, 1.0f },
        { 0.0f, 1.0f },
        { 0.0f, 0.0f },
    };

#   define VERTICES_BINDING_INDEX 0
#   define NOTES_BINDING_INDEX    1

    memset(dst, 0, sizeof *dst);

    dst->program = make_program(shader_name);

    glCreateBuffers(2, dst->vbos);

    glNamedBufferData(dst->vbos[VERTICES_BINDING_INDEX],
            sizeof vertices, vertices, GL_STATIC_DRAW);
    glNamedBufferData(dst->vbos[NOTES_BINDING_INDEX],
            sizeof notes[0] * note_count, notes, GL_STATIC_DRAW);

    glCreateVertexArrays(1, &dst->vao);
    glVertexArrayVertexBuffer(dst->vao, VERTICES_BINDING_INDEX,
            dst->vbos[VERTICES_BINDING_INDEX], 0, sizeof vertices[0]);
    glVertexArrayVertexBuffer(dst->vao, NOTES_BINDING_INDEX,
            dst->vbos[NOTES_BINDING_INDEX], 0, sizeof notes[0]);

    glEnableVertexArrayAttrib(dst->vao, CORNER_LOCATION);
    glVertexArrayAttribFormat(dst->vao, CORNER_LOCATION, 2, GL_FLOAT,
            GL_FALSE, 0);
    glVertexArrayAttribBinding(dst->vao, CORNER_LOCATION,
            VERTICES_BINDING_INDEX);

    configure_notes_vao(dst->vao, NOTES_BINDING_INDEX);

    dst->note_count = note_count;
    dst->vertex_count = LEN(vertices);

    dst->end_tick = notes[note_count - 1].end;
    dst->shader_name = shader_name;
}

static void render_voice_gl(GLFWwindow *window, struct voice_gl *voice,
                            float tick) {
    glUseProgram(voice->program);
    glBindVertexArray(voice->vao);

    int w;
    int h;

    glfwGetFramebufferSize(window, &w, &h);

    glUniform2f(glGetUniformLocation(voice->program, "viewport"),
            (float)w, (float)h);
    glUniform1f(glGetUniformLocation(voice->program, "t"), tick);

    glDrawArraysInstanced(GL_TRIANGLES, 0, voice->vertex_count,
            voice->note_count);
}

static char *shift(int *argc, char ***argv) {
    char *arg = NULL;

    if(*argc) {
        arg = **argv;
        *argc -= 1;
        *argv += 1;
    }

    return arg;
}

static bool endswith(const char *s, const char *suffix) {
    size_t len        = strlen(s);
    size_t suffix_len = strlen(suffix);

    return len >= suffix_len
        && !strncmp(&s[len - suffix_len], suffix, suffix_len);
}

struct input {
    enum { IN_SMF, IN_NOTES } type;

    const char *pathname;
};

static void collect_inputs(struct vec *dst, int argc, char **argv) {
    int default_type = IN_NOTES;
    const char *arg;

    *dst = vec_of(struct input);

    while((arg = shift(&argc, &argv))) {
        if(arg && !strcmp("-i", arg)) {
          const char *pathname = shift(&argc, &argv);

          if (!pathname || pathname[0] == '-')
            die("expected [input pathname] after flag '-i'");

          struct input in = {
              .type = default_type,
              .pathname = pathname,
          };

          if (endswith(pathname, ".mid"))
            in.type = IN_SMF;
          if (endswith(pathname, ".notes"))
            in.type = IN_NOTES;

          vec_push(dst, &in);
        }
    }
}

struct map {
    int input;
    int track;
    int channel;

    const char *shader_name;
};

static void collect_maps(struct vec *dst, int argc, char **argv,
        struct vec *inputs) {
    const char *arg;

    *dst = vec_of(struct map);

    while((arg = shift(&argc, &argv))) {
        if(!strcmp("-map", arg)) {
            char *selector    = shift(&argc, &argv);
            char *shader_name = shift(&argc, &argv);

            if(!selector || selector[0] == '-')
                die("expected input selector after flag '-map'");
            if(!shader_name || shader_name[0] == '-')
                die("expected shader name after '-map [input selector]'");

            struct map map = {
                .input   = -1,
                .track   = -1,
                .channel = -1,

                .shader_name = shader_name,
            };

            char *original = selector;

            selector = xstrdup(original);

            char *sel_track   = NULL;
            char *sel_channel = NULL;

            if((sel_track = strchr(selector, ':')))
                (sel_track++)[0] = '\0';
            if(sel_track && (sel_channel = strchr(sel_track, ':')))
                (sel_channel++)[0] = '\0';

            char *end = NULL;

            map.input = strtol(selector, &end, 10);
            if(*end)
                die("invalid input selector '%s'", original);

            struct input *in = vec_get(inputs, map.input); 

            if(!in)
                die("could not find input %d", map.input);

            if(in->type == IN_SMF && (!sel_track || !sel_channel))
                die("input %d is a midi file but no track and channel selector"
                        " were provided", map.input);

            if(sel_track) {
                end = NULL;
                map.track = strtol(sel_track, &end, 10);
                if(*end)
                    die("invalid input selector '%s'", original);
            }
            if(sel_channel) {
                end = NULL;
                map.channel = strtol(sel_channel, &end, 10);
                if(*end)
                    die("invalid input selector '%s'", original);
            }

            vec_push(dst, &map);

            free(selector);
        }
    }
}

struct vec voices = vec_of(struct voice_gl);

static void process_inputs(struct vec *maps, struct vec *inputs) {
    for(struct map *map = NULL; (map = vec_next(maps, map)); ) {
        struct input *in = vec_get(inputs, map->input);

        assert(in);

        struct voice_gl *voice = vec_push_uninit(&voices);

        size_t notes_count;
        struct note *notes;

        switch(in->type) {

            case IN_SMF:
                notes = load_notes_from_midi(in->pathname, &notes_count,
                                map->track, map->channel);
                break;
            case IN_NOTES:
                notes = load_notes_from_file(in->pathname, &notes_count);
                break;
            default:
                assert(false);
        }

        if(notes_count > 0) {
            say("%dth note start / end: %f / %f",
                    0, notes[0].start, notes[0].end);
            say("%dth note start / end: %f / %f",
                    1, notes[1].start, notes[1].end);
            say("%dth note start / end: %f / %f",
                    2, notes[2].start, notes[2].end);
            say("%dth note start / end: %f / %f",
                    3, notes[3].start, notes[3].end);
        }

        make_voice_gl(voice, notes, notes_count, map->shader_name);

        free(notes);
    }
}

static void collect_config(int argc, char **argv) {
    const char *arg;

    config = (struct config) {
        .width  = 800,
        .height = 800,
        
        .bpm           = 80,
        .tick_per_beat = 40,

        .fps         = 60,
        .tick_offset = 0,
        .output      = "out.mp4"
    };

    while((arg = shift(&argc, &argv))) {
        size_t *dst = NULL;

        if(arg[0] == '-') {
            if(arg[1] == 'w' && !arg[2])
                dst = &config.width;
            if(arg[1] == 'h' && !arg[2])
                dst = &config.height;

            if(!strcmp(&arg[0], "-bpm"))
                dst = &config.bpm;
            if(!strcmp(&arg[0], "-tick_per_beat"))
                dst = &config.tick_per_beat;

            if(!strcmp(&arg[0], "-fps"))
                dst = &config.fps;
            if(!strcmp(&arg[0], "-tick_offset"))
                dst = &config.tick_offset;
            if(!strcmp(&arg[0], "-output") || (arg[1] == 'o' && !arg[2])) {
                const char *pathname = shift(&argc, &argv);
                if(!pathname)
                    die("expected output pathname after flag '%s'", arg);

                config.output = pathname;
            }
        }

        if(dst) {
            const char *value = shift(&argc, &argv);
            if(!value || value[0] == '-')
                die("expected integer value after flag '%s'", arg);

            char *end;
            *dst = strtol(value, &end, 0);
            if(*end)
                die("invalid value '%s' for flag '%s'", value, arg);
        }
    }
}

static void init(int argc, char **argv) {
    struct vec inputs;
    struct vec maps;

    collect_config(argc, argv);

    collect_inputs(&inputs, argc, argv);
    collect_maps(&maps, argc, argv, &inputs);

    process_inputs(&maps, &inputs);
}

static void render_voices(GLFWwindow *window, float tick) {
    for(struct voice_gl *it = NULL; (it = vec_next(&voices, it)); ) {
        render_voice_gl(window, it, tick);
    }
}

static void render(GLFWwindow *window) {
    if(!config.output) {
    }

    double tps = (config.tick_per_beat * config.bpm) / 60.0;

    double last_tick = 0.0;

    for(struct voice_gl *it = NULL; (it = vec_next(&voices, it)); )
        last_tick = last_tick > it->end_tick ? last_tick : it->end_tick;

    last_tick += 2.0 * config.tick_offset;

#   define BUFSIZE (3 * config.width * config.height)

    void *buffer = xmalloc(BUFSIZE);

#   define CMD \
    "ffmpeg -y -f rawvideo -s %lux%lu -pix_fmt rgb24 -r %lu -i -" \
    " -vf vflip -an -b:v 2000k %s"

    size_t needed = snprintf(NULL, 0, CMD, config.width, config.height,
                        config.fps, config.output);

    char *cmd = malloc(needed + 1);

    snprintf(cmd, needed + 1, CMD, config.width, config.height, config.fps,
                config.output);

    say("popen `%s`...", cmd);

    FILE *ffstream = popen(cmd, "w");
    
    if(!ffstream)
        die("popen failed: %s", strerror(errno));

    size_t frame_index = 0;
    
    for(;;) {
        double elapsed = (double)frame_index / config.fps;
        double current_tick = (elapsed * tps) - config.tick_offset;
        
        if(current_tick > last_tick)
            break;

        glClear(GL_COLOR_BUFFER_BIT);

        render_voices(window, current_tick);

        glReadPixels(0, 0, config.width, config.height, GL_RGB,
                GL_UNSIGNED_BYTE, buffer);

        fwrite(buffer, BUFSIZE, 1, ffstream);

        frame_index += 1;
    }

    pclose(ffstream);

    free(buffer);
}

static void loop(GLFWwindow *window) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    double tps = (config.tick_per_beat * config.bpm) / 60.0;

    while(!glfwWindowShouldClose(window)) {
        if(should_reload_shaders)
            goto reload;

        glClear(GL_COLOR_BUFFER_BIT);

        if(score.state == SCORE_PLAYING) {
            double elapsed = glfwGetTime();
            double current_tick = elapsed * tps;

            score.current_tick = (float)current_tick;
        }

        if(score.state == SCORE_RENDER) {
            say("starting to render...");

            render(window);

            score.state = SCORE_STOP;
        }

        render_voices(window, score.current_tick);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    return;
reload:
    for(struct voice_gl *it = NULL; (it = vec_next(&voices, it)); ) {
        reload_voice_shader(it);
    }

    should_reload_shaders = false;

    loop(window);
}

int main(int argc, char **argv) {
    argc -= 1;
    argv += 1;

    if(!glfwInit())
        die("could not initialize openGL");

    glfwSetErrorCallback(error_callback);

    atexit(glfwTerminate);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    GLFWwindow *window =
        glfwCreateWindow(800, 800, "Scrolling Score", NULL, NULL);

    if(!window)
        die("could not create window");

    glfwMakeContextCurrent(window);

    if(glewInit() != GLEW_OK)
        die("could not load extensions");

    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetKeyCallback(window, key_callback);

    glfwSwapInterval(1);

    reset_score();

    init(argc, argv);

    glfwSetWindowSize(window, config.width, config.height);
    glfwShowWindow(window);

    loop(window);

    glfwDestroyWindow(window);
}
