#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>

#define LEN(a) (sizeof (a) / sizeof (a)[0])

__attribute__((noreturn)) extern void die(const char *fmt, ...);

extern void say(const char *fmt, ...);

extern void *xmalloc(size_t n);

extern void *xreallocarray(void *p, size_t n, size_t size);

extern char *xstrdup(const char *s);

extern char *concat(const char *s0, ...);

extern char *slurp(const char *pathname);

struct vec {
    size_t len;
    size_t cap;
    /* element size */
    size_t ssz;

    void *alloc;
};

void vec_reserve(struct vec *v, size_t additional);

void *vec_push_uninit(struct vec *v);
void *vec_push(struct vec *v, void *src);
void *vec_pop(struct vec *v);
void *vec_get(struct vec *v, size_t index);

#define vec_of(T) ((struct vec) { .ssz = sizeof(T) })

inline static void *vec_last(struct vec *v) {
    return vec_get(v, v->len ? v->len - 1 : v->len);
}

void *vec_next(struct vec *v, void *it);
void *vec_prev(struct vec *v, void *it);

#endif /* COMMON_H */
