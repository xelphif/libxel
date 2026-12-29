/*
 * Copyright (c) 2026 Joshua Quiroz
 * SPDX-License-Identifier: MIT
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "vec.h"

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
  size_t len = vec_len(v);

  return len ? (char *)v + (len - 1) * t : NULL;
}

/*
 * Reallocate vector with a capacity of exactly `n`. A null vector is allocated
 * and starts out empty.
 */
static void setcap(void **v, size_t n, size_t t) {
  struct vec *m = realloc(*v ? vec_meta(*v) : NULL, vsize(n, t));

  vec_assert(m);

  if (!*v) m->used = 0;
  m->allocated = n;

  // point to the first element in the array to preserve indexing
  *v = m + 1;
}

/*
 * Grow vector to fit `n` more elements, if necessary. Doubling keeps a push
 * amortized, and adding `n` covers a capacity of zero.
 */
void _vec_grow(void **v, size_t n, size_t t) {
  size_t cap = vec_cap(*v);

  if (n <= cap - vec_len(*v)) return;

  vec_assert(n <= SIZE_MAX - cap * 2);

  setcap(v, cap * 2 + n, t);
}

/*
 * Shrink capacity to `n`, or to the length if `n` is smaller.
 */
void _vec_shrink_to(void **v, size_t n, size_t t) {
  if (n < vec_len(*v)) n = vec_len(*v);

  if (n >= vec_cap(*v)) return;

  setcap(v, n, t);
}

/*
 * Extend length by `n`, returning the first new element.
 */
void *_vec_extend(void **v, size_t n, size_t t) {
  _vec_grow(v, n, t);

  // still null if there was nothing to add
  if (!*v) return NULL;

  struct vec *m   = vec_meta(*v);
  size_t      len = m->used;

  m->used += n;

  return (char *)*v + len * t;
}

/*
 * Reduce length to `n`, returning the final element.
 */
void *_vec_truncate(void *v, size_t n, size_t t) {
  if (n < vec_len(v)) vec_meta(v)->used = n;

  return vlast(v, t);
}

/*
 * Move element at `i` to the end of the vector, shifting the elements after it
 * to the left.
 */
void _vec_rotate(void *v, size_t i, size_t t) {
  vec_assert(i < vec_len(v));

  char *src = (char *)v + i * t;
  char *end = vlast(v, t);
  char  e[t];

  memcpy(e, src, t);
  memmove(src, src + t, end - src);
  memcpy(end, e, t);
}

/*
 * Set length to `n`, returning the final element.
 */
void *_vec_resize(void **v, size_t n, size_t t) {
  size_t len = vec_len(*v);

  if (n > len) _vec_grow(v, n - len, t);

  if (*v) vec_meta(*v)->used = n;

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
