#ifndef VEC_H
#define VEC_H

#include <assert.h>
#include <string.h>

/*
 * Dynamic array implementation that preserves type safety and array indexing.
 *
 * A vector is a pointer to its first element, and its metadata is stored right
 * before that. It begins as a null pointer, which must be initialized before
 * use. Only vec_len, vec_cap, vec_is_empty, vec_peek, and vec_destroy accept a
 * null vector.
 *
 * - `v` is evaluated more than once, so it must be a variable or a field and
 *   not an expression with side effects. Any other argument is evaluated once.
 * - Growing or shrinking capacity may move the vector, which invalidates any
 *   pointers to its elements.
 * - Panics are asserts, and are therefore lost when compiling with NDEBUG.
 */

struct vec {
  size_t used;
  size_t allocated;
};

/* Calculate offset for metadata header */
#define vec_meta(v) ((struct vec *)(v) - 1)
#define vec_len(v) ((v) ? vec_meta((v))->used : 0)
#define vec_cap(v) ((v) ? vec_meta((v))->allocated : 0)

#define vec_is_empty(v) (vec_len((v)) == 0)

/* Pointer to the final element, or NULL if the vector is empty */
#define vec_peek(v) (vec_is_empty((v)) ? NULL : &(v)[vec_len((v)) - 1])

/*
 * Initialize a vector from a null pointer. If a size hint is not provided use
 * INIT_ALLOC.
 */
void _vec_init(void **v, size_t n, size_t t);
#define vec_init(v) (_vec_init((void **)(v), 0, sizeof(**(v))))
#define vec_init_n(v, n) (_vec_init((void **)(v), (n), sizeof(**(v))))

void _vec_destroy(void *v);
/* Free vector and set it to null. If it is already null, this is a no-op */
#define vec_destroy(v) (_vec_destroy((void *)(v)), (v) = NULL)

void _vec_grow(void **v, size_t n, size_t t);
/*
 * Grow capacity to fit at least `n` more elements. If they already fit, this is
 * a no-op.
 * Panics if the new capacity is too large to allocate.
 */
#define vec_reserve(v, n) (_vec_grow((void **)&(v), (n), sizeof(*(v))))

/* Push element to the end of the array and return element */
#define vec_push(v, e)                                                         \
  ({                                                                           \
    typeof(*(v)) e_ = (e);                                                     \
    vec_reserve((v), 1);                                                       \
    (v)[vec_meta((v))->used++] = e_;                                           \
  })

/*
 * Pop element from the end of the vector and return element.
 * Panics if attempting to pop from an empty vector.
 */
#define vec_pop(v) (assert(vec_meta((v))->used > 0), (v)[--vec_meta((v))->used])

/*
 * Insert an element `e` at an index `i`, shifting all elements after `i` to the
 * right. Returns the inserted element.
 * Panics if `i` is greater than the length of the vector.
 */
#define vec_insert(v, i, e)                                                    \
  ({                                                                           \
    size_t i_ = (i);                                                           \
    typeof(*(v)) e_ = (e);                                                     \
    assert(i_ <= vec_meta((v))->used);                                         \
    vec_reserve((v), 1);                                                       \
    memmove((v) + i_ + 1, (v) + i_,                                            \
            (vec_meta((v))->used - i_) * sizeof(*(v)));                        \
    vec_meta((v))->used++;                                                     \
    (v)[i_] = e_;                                                              \
  })

/*
 * Remove element at index `i` and shift remaining elements to the left. Return
 * removed element.
 * Panics if `i` is greater than or equal to the length of the vector.
 */
#define vec_remove(v, i)                                                       \
  ({                                                                           \
    size_t i_ = (i);                                                           \
    assert(i_ < vec_meta((v))->used);                                          \
    typeof(*(v)) e_ = (v)[i_];                                                 \
    vec_meta((v))->used--;                                                     \
    memmove((v) + i_, (v) + i_ + 1,                                            \
            (vec_meta((v))->used - i_) * sizeof(*(v)));                        \
    e_;                                                                        \
  })

void _vec_shrink_to(void **v, size_t n, size_t t);
/*
 * Shrink capacity to a lower bound. Guarantees capacity will be at least the
 * length of the vector. If the current capacity is less than `n`, this is a
 * no-op.
 */
#define vec_shrink_to(v, n) (_vec_shrink_to((void **)&(v), (n), sizeof(*(v))))

/*
 * Shrink capacity to the length of the vector. If the length is already equal
 * to the capacity, this is a no-op.
 */
#define vec_shrink_to_fit(v) (vec_shrink_to((v), 0))

void *_vec_extend(void **v, size_t n, size_t t);
/*
 * Extend vector by `n` indeterminate elements. Returns a pointer to the first
 * new element.
 */
#define vec_extend(v, n)                                                       \
  ((typeof(v))_vec_extend((void **)&(v), (n), sizeof(*(v))))

void *_vec_append(void **v, const void *src, size_t n, size_t t);
/*
 * Append `n` elements from a src pointer to the end of the vector. `src` must
 * have the same element type, and must not point into the vector itself.
 * Returns a pointer to the first new element.
 */
#define vec_append(v, src, n)                                                  \
  ((typeof(v))_vec_append((void **)&(v), (src), (n), sizeof(*(v))))

void *_vec_truncate(void *v, size_t n, size_t t);
/*
 * Reduces the length of the vector to `n`. If `n` is greater than or equal to
 * the length, this is a no-op. Returns a pointer to the final element, or NULL
 * if the vector is empty.
 */
#define vec_truncate(v, n) ((typeof(v))_vec_truncate((v), (n), sizeof(*(v))))

void *_vec_resize(void **v, size_t n, size_t t);
/*
 * Resize length of vector to `n`. Any new elements are indeterminate. Returns a
 * pointer to the final element, or NULL if the vector is empty.
 */
#define vec_resize(v, n)                                                       \
  ((typeof(v))_vec_resize((void **)&(v), (n), sizeof(*(v))))

/*
 * Set length to zero. This does not affect capacity.
 */
#define vec_clear(v) ((void)(vec_meta((v))->used = 0))

#endif
