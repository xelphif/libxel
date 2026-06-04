#include <stdlib.h>

#include "vec.h"

#define INIT_ALLOC 16

/*
 * Initialize a new vector from a null pointer.
 * If the size hint `n` is not provided, use INIT_ALLOC.
 */
void _vec_init(void **v, size_t n, size_t t) {
  assert(!*v);

  n = n ? n : INIT_ALLOC;

  /* Allocate enough for the array header and an initial capacity */
  *v = malloc(sizeof(struct vec) + n * t);

  struct vec *m = *v;

  m->used = 0;
  m->allocated = n;

  /* Point to the first element in the array to preserve indexing */
  *v = m + 1;
}

/*
 * Grow array to fit new elements.
 */
void _vec_grow(void **v, size_t n, size_t t) {
  struct vec *m = vec_meta(*v);

  /* Shift until an appropriate size is found to fit the new elements */
  while (m->allocated < m->used + n) m->allocated <<= 1;

  /* Reallocate based on calculated size and update pointer */
  m = realloc(m, sizeof(struct vec) + m->allocated * t);

  assert(m);

  *v = m + 1;
}

/*
 * Shrink vector to fit elements.
 */
void _vec_shrink_to(void **v, size_t n, size_t t) {
  struct vec *m = vec_meta(*v);

  /* If vector is already at capacity, do nothing */
  if (!(m->allocated > n)) return;

  /* Set capacity to current amount of elements */
  m->allocated = n;

  m = realloc(m, sizeof(struct vec) + m->allocated * t);

  assert(m);

  *v = m + 1;
}


void _vec_destroy(void *v) { free(vec_meta(v)); }
