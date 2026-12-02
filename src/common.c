#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/stat.h>

#include "common.h"

__attribute__((noreturn)) extern void die(const char *fmt, ...) {
    fprintf(stderr, "fatal: ");

    va_list ap;
    va_start(ap, fmt);

    vfprintf(stderr, fmt, ap);

    va_end(ap);

    fprintf(stderr, ".\n");

    exit(1);
}

extern void say(const char *fmt, ...) {
    fprintf(stderr, "say: ");

    va_list ap;
    va_start(ap, fmt);

    vfprintf(stderr, fmt, ap);

    va_end(ap);

    fprintf(stderr, ".\n");
}

extern void *xmalloc(size_t n) {
    return malloc(n) ?: (die("out of memory"), NULL);
}

extern void *xreallocarray(void *p, size_t n, size_t size) {
    return reallocarray(p, n, size) ?: (die("out of memory"), NULL);
}

extern char *xstrdup(const char *s) {
    return strdup(s) ?: (die("out of memory"), NULL);
}

extern char *concat(const char *s0, ...) {
    size_t needed = 0;

    va_list ap;

    va_start(ap, s0);
    for(const char *s = s0; s; s = va_arg(ap, const char *))
        needed += strlen(s);
    va_end(ap);

    char *ret = xmalloc(needed + 1);
    ret[0] = '\0';

    va_start(ap, s0);
    for(const char *s = s0; s; s = va_arg(ap, const char *))
        strcat(ret, s);
    va_end(ap);

    return ret;
}

extern char *slurp(const char *pathname) {
    FILE *stream = fopen(pathname, "r");

    if(!stream)
        die("could not open %s: %s", pathname, strerror(errno));

    struct stat st;
    if(fstat(fileno(stream), &st) != 0)
        die("could not read stats for %s: %s", pathname, strerror(errno));

    size_t len = st.st_size;
    char *buf = xmalloc(len + 1);

    size_t nread = fread(buf, 1, len, stream);
    if(nread != len) {
        if(ferror(stream)) {
            die("could not read file %s: %s", pathname, strerror(errno));
        } else {
            die("could not read file %s: expected %lu bytes, got %lu",
                    pathname, len, nread);
        }
    }

    buf[len] = '\0';

    fclose(stream);

    return buf;
}

inline static void vec_grow(struct vec *v, size_t new_cap) {
    assert(v->len <= new_cap);
    v->alloc = xreallocarray(v->alloc, new_cap, v->ssz);
    v->cap = new_cap;
}

void vec_reserve(struct vec *v, size_t additional) {
    size_t cap = v->cap;

    while(v->len + additional > cap)
        cap = cap ? 2 * cap : additional;

    if(v->cap != cap)
        vec_grow(v, cap);
}

inline static void *vec_get_unchecked(struct vec *v, size_t i) {
    return v->alloc + i * v->ssz;
}

void *vec_push_uninit(struct vec *v) {
    vec_reserve(v, 1);
    return vec_get_unchecked(v, v->len++);
}

void *vec_push(struct vec *v, void *src) {
    void *dst = vec_push_uninit(v);
    return memcpy(dst, src, v->ssz);
}

void *vec_pop(struct vec *v) {
    return v->len ? vec_get_unchecked(v, --v->len) : NULL;
}

void *vec_get(struct vec *v, size_t index) {
    return v->len > index ? vec_get_unchecked(v, index) : NULL;
}

size_t vec_index_of(struct vec *v, void *elem) {
    ptrdiff_t offset = elem - v->alloc;
    assert(offset >= 0
            && (size_t)offset / v->ssz < v->len
            && (size_t)offset % v->ssz == 0);
    return offset / v->ssz;
}

void *vec_next(struct vec *v, void *it) {
    if(!it)
        return vec_get(v, 0);

    return vec_get(v, vec_index_of(v, it) + 1);
}

void *vec_prev(struct vec *v, void *it) {
    if(!it)
        return vec_last(v);

    size_t index = vec_index_of(v, it);
    if(index > 0)
        return vec_get_unchecked(v, index - 1);
    return NULL;
}
