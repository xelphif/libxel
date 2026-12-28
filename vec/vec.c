#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "vec.h"

#define INIT_ALLOC 16

void _vec_panic(const char *expr, const char *file, int line) {
  fprintf(stderr, "%s:%d: vec: panic: %s\n", file, line, expr);
  abort();
}

/*
 * Size in bytes of a vector with capacity `n`. Panics if it does not fit in
 * size_t.
 */
static size_t vsize(size_t n, size_t t) {
  vec_assert(n <= (SIZE_MAX - sizeof(struct vec)) / t);

  return sizeof(struct vec) + n * t;
}

/*
 * Pointer to the final element, or NULL if there is none.
 */
static void *vlast(void *v, size_t t) {
  size_t len = vec_meta(v)->used;

  return len ? (char *)v + (len - 1) * t : NULL;
}

/*
 * Initialize a new vector from a null pointer.
 * If the size hint `n` is not provided, use INIT_ALLOC.
 */
void _vec_init(void **v, size_t n, size_t t) {
  vec_assert(!*v);

  n = n ? n : INIT_ALLOC;

  /* Allocate enough for the array header and an initial capacity */
  struct vec *m = malloc(vsize(n, t));

  vec_assert(m);

  m->used      = 0;
  m->allocated = n;

  /* Point to the first element in the array to preserve indexing */
  *v = m + 1;
}

/*
 * Reallocate vector with a capacity of exactly `n`.
 */
static void setcap(void **v, size_t n, size_t t) {
  struct vec *m = realloc(vec_meta(*v), vsize(n, t));

  vec_assert(m);

  m->allocated = n;

  *v = m + 1;
}

/*
 * Grow vector to fit `n` more elements, if necessary. Doubling keeps a push
 * amortized, unless it is still not enough (e.g. when starting from a capacity
 * of zero).
 */
void _vec_grow(void **v, size_t n, size_t t) {
  struct vec *m = vec_meta(*v);

  if (n <= m->allocated - m->used) return;

  vec_assert(n <= SIZE_MAX - m->allocated * 2);

  setcap(v, m->allocated * 2 + n, t);
}

/*
 * Shrink capacity to `n`, or to the length if `n` is smaller.
 */
void _vec_shrink_to(void **v, size_t n, size_t t) {
  struct vec *m = vec_meta(*v);

  if (n < m->used) n = m->used;

  if (n >= m->allocated) return;

  setcap(v, n, t);
}

/*
 * Extend length by `n`, returning the first new element.
 */
void *_vec_extend(void **v, size_t n, size_t t) {
  _vec_grow(v, n, t);

  struct vec *m   = vec_meta(*v);
  size_t      len = m->used;

  m->used += n;

  return (char *)*v + len * t;
}

/*
 * Reduce length to `n`, returning the final element.
 */
void *_vec_truncate(void *v, size_t n, size_t t) {
  struct vec *m = vec_meta(v);

  if (n < m->used) m->used = n;

  return vlast(v, t);
}

/*
 * Set length to `n`, returning the final element.
 */
void *_vec_resize(void **v, size_t n, size_t t) {
  size_t len = vec_meta(*v)->used;

  if (n > len) _vec_grow(v, n - len, t);

  vec_meta(*v)->used = n;

  return vlast(*v, t);
}

/*
 * Copy `n` elements from `src` to the end of the vector, returning the first
 * new element.
 */
void *_vec_append(void **v, const void *src, size_t n, size_t t) {
  void *dst = _vec_extend(v, n, t);

  // src may be a null pointer when there is nothing to copy
  if (n) memcpy(dst, src, n * t);

  return dst;
}

void _vec_destroy(void *v) {
  if (v) free(vec_meta(v));
}
