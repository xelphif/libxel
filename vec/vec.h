#ifndef VEC_H
#define VEC_H

#include <assert.h>
#include <string.h>

/*
 * Dynamic array implementation that preserves type safety and array indexing.
 */

struct vec {
  size_t used;
  size_t allocated;
};

/* Calculate offset for metadata header */
#define vec_meta(v) ((struct vec *)(((void *)(v)) - sizeof(struct vec)))
#define vec_len(v) ((v) ? vec_meta((v))->used : 0)
#define vec_cap(v) ((v) ? vec_meta((v))->allocated : 0)

#define vec_is_empty(v) (vec_len((v)) == 0)

#define vec_peek(v) ((v) ? &(v)[vec_len((v)) - 1] : (void) 0)

/*
 * Initialize a vector from a null pointer. If a size hint is not provided use
 * INIT_ALLOC.
 */
void _vec_init(void **v, size_t n, size_t t);
#define vec_init(v) (_vec_init((void **)(v), 0, sizeof(**(v))))
#define vec_init_n(v, n) (_vec_init((void **)(v), (n), sizeof(**(v))))

void _vec_destroy(void *v);
#define vec_destroy(v) (_vec_destroy((void *)(v)), (v) = NULL)

/* Grow vector if necessary */
void _vec_grow(void **v, size_t n, size_t t);
#define vec_maybe_grow(v, n)                                                   \
  (!(vec_meta((v))->allocated >= vec_meta((v))->used + (n))                    \
       ? _vec_grow((void **)&(v), (n), sizeof(*(v)))                           \
       : (void) 0)

#define vec_reserve(v, n) (vec_maybe_grow((v), (n)))

/* Push element to the end of the array and return element */
#define vec_push(v, e)                                                         \
  (vec_maybe_grow((v), 1), (v)[vec_meta((v))->used++] = (e))

/*
 * Pop element from the end of the vector and return element.
 * Panics if attempting to pop from an empty vector.
 */
#define vec_pop(v) (assert(vec_meta((v))->used > 0), (v)[--vec_meta((v))->used])

/*
 * Insert an element `e` at an index `i`, shifting all elements after `i` to the
 * right.
 * Panics if `i` is greater than the length of the vector.
 */
#define vec_insert(v, i, e)                                                    \
  (assert(!(vec_meta((v))->used < (i))), vec_maybe_grow((v), 1),               \
   memmove((v) + (i) + 1, (v) + (i),                                           \
           (vec_meta((v))->used++ - (i)) * sizeof(*(v))),                      \
   (v)[(i)] = e)

/*
 * Remove element at index `i` and shift remaining elements to the left. Return
 * removed element.
 * Panics if `i` is greater than or equal to the length of the vector.
 */
#define vec_remove(v, i)                                                       \
  ({                                                                           \
    assert(vec_meta((v))->used > (i));                                         \
    typeof((v)[0]) e = (v)[(i)];                                               \
    memmove((v) + (i), (v) + (i) + 1,                                          \
            (--vec_meta((v))->used - (i)) * sizeof(*(v)));                     \
    e;                                                                         \
  })

void _vec_shrink_to(void **v, size_t n, size_t t);
/*
 * Shrink capacity to a lower bound. Guarantees capacity will be at least the
 * length of the vector. If the current capacity is less than `n`, this is a
 * no-op.
 */
#define vec_shrink_to(v, n)                                                    \
  ((void)_vec_shrink_to((void **)&(v),                                         \
                        (n) > vec_meta((v))->used ? (n) : vec_meta((v))->used, \
                        sizeof(*(v))))

/*
 * Shrink capacity to the length of the vector. If the length is already equal
 * to the capacity, this is a no-op.
 */
#define vec_shrink_to_fit(v)                                                   \
  ((void)_vec_shrink_to((void **)&(v), vec_meta((v))->used, sizeof(*(v))))

/*
 * Extend vector by `n` elements. Returns a pointer to the first new element.
 */
#define vec_extend(v, n)                                                       \
  (vec_maybe_grow((v), (n)), &(v)[(vec_meta((v))->used += n) - n])

/*
 * Append `n` elements from a src pointer to the end of the vector.
 * Returns point to vector.
 */
#define vec_append(v, src, n)                                                  \
  (memcpy(vec_extend((v), (n)), (src), (n) * sizeof(*(src))))

/*
 * Reduces the length of the vector to `n`. If `n` is greater than or equal to
 * the length, this is a no-op. Returns a pointer to the last element.
 */
#define vec_truncate(v, n)                                                     \
  (&(v)[((n) < vec_meta((v))->used ? (vec_meta((v))->used = n)                 \
                                   : (vec_meta((v))->used)) -                  \
        1])

/*
 * Resize length of vector to `n`. Returns a pointer to the final element in
 * the vector.
 */
#define vec_resize(v, n)                                                       \
  ((n) > vec_meta((v))->used ? vec_extend((v), n - vec_meta((v))->used)        \
                             : vec_truncate((v), (n)))

/*
 * Set length to zero. This does not affect capacity.
 */
#define vec_clear(v) (&(v)[vec_meta((v))->used = 0])

#endif
