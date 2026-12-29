/*
 * invar specification for vec.
 *
 * A vector is a pair (s, c) of a finite sequence s and a capacity c, where
 * |s| <= c always holds. We compare vec against a plain array, `struct model`,
 * which plays the role of s.
 */

#include <signal.h>
#include <stdint.h>

#include "invar.h"
#include "vec.h"

#define MAX_INIT  32 /* longest vector built by genvec */
#define MAX_OPS   64 /* longest operation sequence */
#define MAX_CHUNK 8  /* most elements a single operation can add */
#define MAX_MODEL (MAX_INIT + (MAX_OPS + 2) * MAX_CHUNK)

/*
 * Model
 */

struct model {
  int    s[MAX_MODEL];
  size_t len;
  size_t cap;
};

static struct model snapshot(int *v) {
  struct model m = {.len = vec_len(v), .cap = vec_cap(v)};
  if (v) memcpy(m.s, v, m.len * sizeof(int));
  return m;
}

/* Replace `del` elements at `i` with `ins` elements from `src`. */
static void splice(struct model *m, size_t i, size_t del, const int *src,
                   size_t ins) {
  memmove(m->s + i + ins, m->s + i + del, (m->len - i - del) * sizeof(int));
  if (ins) memcpy(m->s + i, src, ins * sizeof(int));
  m->len += ins - del;
}

/* The vector holds the same contents, and |s| <= c. */
static bool agrees(struct invar_context *ctx, int *v, const struct model *m) {
  INVAR_CHECK(vec_len(v) <= vec_cap(v));
  INVAR_CHECK(vec_len(v) == m->len);
  INVAR_CHECK(vec_peek(v) == (m->len ? v + m->len - 1 : NULL));

  for (size_t i = 0; i < m->len; i++)
    INVAR_CHECK(v[i] == m->s[i]);

  return true;
}

/*
 * Generators
 */

static void vfree(void *ptr) { vec_destroy(*(int **)ptr); }

static int genelem(struct invar_context *ctx) {
  return invar_draw_range(ctx, 0, 100);
}

/* Construct a vector by pushing, starting from either a null vector or a
 * reserved one. Small capacities make |s| = c common. We return its address,
 * since growing moves the buffer. */
static INVAR_GENERATOR(int **, genvec) {
  int **v = invar_alloc(ctx, sizeof(int *));
  invar_defer(ctx, vfree, v);

  if (invar_draw_bool(ctx)) vec_reserve(*v, invar_draw_range(ctx, 0, 8));

  for (size_t i = 0; invar_draw_more(ctx, i, MAX_INIT); i++)
    vec_push(*v, genelem(ctx));

  invar_note(ctx, "%s with length %zu, capacity %zu",
             *v ? "vector" : "null vector", vec_len(*v), vec_cap(*v));

  return v;
}

/*
 * Model property
 */

/* Apply one legal operation to both the vector and the model, and check what it
 * returns along with its effect on capacity. */
static bool step(struct invar_context *ctx, int **v, struct model *m) {
  enum {
    PUSH,
    POP,
    INSERT,
    REMOVE,
    EXTEND,
    APPEND,
    TRUNCATE,
    RESIZE,
    CLEAR,
    RESERVE,
    SHRINK,
    OPS
  };

  size_t n = m->len, need = 0;
  size_t i = invar_draw_range(ctx, 0, n),
         k = invar_draw_range(ctx, 0, MAX_CHUNK);
  int x    = genelem(ctx), t[MAX_CHUNK], *p;

  for (size_t j = 0; j < MAX_CHUNK; j++)
    t[j] = x + j;

  switch (invar_draw_range(ctx, 0, OPS - 1)) {
  case PUSH:
    invar_note(ctx, "push %d", x);
    vec_push(*v, x);
    splice(m, n, 0, &x, 1);
    need = n + 1;
    break;

  case POP:
    if (n == 0) break;
    invar_note(ctx, "pop");
    INVAR_CHECK(vec_pop(*v) == m->s[n - 1]);
    splice(m, n - 1, 1, NULL, 0);
    break;

  case INSERT:
    invar_note(ctx, "insert %d at %zu", x, i);
    vec_insert(*v, i, x);
    splice(m, i, 0, &x, 1);
    need = n + 1;
    break;

  case REMOVE:
    if (i == n) break;
    invar_note(ctx, "remove at %zu", i);
    INVAR_CHECK(vec_remove(*v, i) == m->s[i]);
    splice(m, i, 1, NULL, 0);
    break;

  case EXTEND: // new elements are indeterminate, so we fill them in
    invar_note(ctx, "extend by %zu", k);
    p = vec_extend(*v, k);
    INVAR_CHECK(p == (*v ? *v + n : NULL));
    if (k) memcpy(p, t, k * sizeof(int));
    splice(m, n, 0, t, k);
    need = n + k;
    break;

  case APPEND:
    invar_note(ctx, "append %zu elements", k);
    p = vec_append(*v, t, k);
    INVAR_CHECK(p == (*v ? *v + n : NULL));
    splice(m, n, 0, t, k);
    need = n + k;
    break;

  case TRUNCATE:
    invar_note(ctx, "truncate to %zu", i + k);
    p = vec_truncate(*v, i + k);
    INVAR_CHECK(p == vec_peek(*v));
    if (i + k < n) splice(m, i + k, n - i - k, NULL, 0);
    break;

  case RESIZE:
    invar_note(ctx, "resize to %zu", i + k);
    p = vec_resize(*v, i + k);
    INVAR_CHECK(p == vec_peek(*v));
    for (size_t j = n; j < i + k; j++)
      (*v)[j] = m->s[j] = x;
    m->len = need = i + k;
    break;

  case CLEAR:
    invar_note(ctx, "clear");
    vec_clear(*v);
    m->len = 0;
    break;

  case RESERVE:
    invar_note(ctx, "reserve %zu", k);
    vec_reserve(*v, k);
    need = n + k;
    break;

  case SHRINK:
    invar_note(ctx, "shrink to %zu", i + k);
    vec_shrink_to(*v, i + k);
    if (m->cap > n) m->cap = i + k < n ? n : i + k < m->cap ? i + k : m->cap;
    break;
  }

  // Capacity only changes if what we need does not fit. How much it grows is
  // unspecified, so the model adopts it.
  if (need <= m->cap)
    INVAR_CHECK(vec_cap(*v) == m->cap);
  else
    INVAR_CHECK(vec_cap(*v) >= need);
  m->cap = vec_cap(*v);

  return true;
}

/* The vector agrees with the model after each step of any legal sequence. */
INVAR_PROPERTY(model_agrees) {
  int        **v = genvec(ctx);
  struct model m = snapshot(*v);

  for (size_t i = 0; invar_draw_more(ctx, i, MAX_OPS); i++) {
    INVAR_CHECK(step(ctx, v, &m));
    INVAR_CHECK(agrees(ctx, *v, &m));
  }

  return true;
}

/*
 * Capacity and null vectors
 */

/* After reserve(n), the next n pushes do not move the buffer. */
INVAR_PROPERTY(reserve_promise) {
  int  **v = genvec(ctx);
  size_t n = invar_draw_range(ctx, 0, 64);

  vec_reserve(*v, n);
  int *before = *v;

  for (size_t i = 0; i < n; i++)
    vec_push(*v, 0);

  return *v == before;
}

/* A null vector stays null until there is something to store. */
INVAR_PROPERTY(null_is_empty) {
  int *v = NULL;

  vec_reserve(v, 0);
  vec_shrink_to_fit(v);
  vec_clear(v);

  INVAR_CHECK(!vec_append(v, NULL, 0));
  INVAR_CHECK(!vec_extend(v, 0));
  INVAR_CHECK(!vec_resize(v, 0));
  INVAR_CHECK(!v);

  return true;
}

/* Destroying leaves a null vector, which can be destroyed or used again. */
INVAR_PROPERTY(destroy_is_null) {
  int **v = genvec(ctx);

  vec_destroy(*v);
  INVAR_CHECK(!*v);
  vec_destroy(*v);

  vec_push(*v, 1);

  return vec_len(*v) == 1 && (*v)[0] == 1;
}

/*
 * Macro arguments
 *   vec's operations are macros, so an argument that is an expression can be
 *   regrouped, or evaluated again after the length has changed.
 */

INVAR_PROPERTY(expressions) {
  int        **v = genvec(ctx);
  struct model m = snapshot(*v);

  int x = m.len;
  vec_push(*v, (int)vec_len(*v));
  splice(&m, m.len, 0, &x, 1);
  INVAR_CHECK(agrees(ctx, *v, &m));

  vec_insert(*v, vec_len(*v), x);
  splice(&m, m.len, 0, &x, 1);
  INVAR_CHECK(agrees(ctx, *v, &m));

  INVAR_CHECK(vec_remove(*v, vec_len(*v) - 1) == x);
  splice(&m, m.len - 1, 1, NULL, 0);
  INVAR_CHECK(agrees(ctx, *v, &m));

  vec_append(*v, m.s, vec_len(*v));
  splice(&m, m.len, 0, m.s, m.len);
  INVAR_CHECK(agrees(ctx, *v, &m));

  int *p = vec_extend(*v, x + 1);

  return p == *v + m.len;
}

/*
 * Illegal operations
 */

INVAR_PROPERTY(pop_empty_aborts) {
  int **v = genvec(ctx);
  vec_clear(*v);

  invar_expect(ctx, SIGABRT);
  return vec_pop(*v);
}

INVAR_PROPERTY(insert_past_end_aborts) {
  int  **v = genvec(ctx);
  size_t i = vec_len(*v) + 1 + invar_draw_u8(ctx);

  invar_expect(ctx, SIGABRT);
  vec_insert(*v, i, 0);

  return false;
}

INVAR_PROPERTY(remove_past_end_aborts) {
  int  **v = genvec(ctx);
  size_t i = vec_len(*v) + invar_draw_u8(ctx);

  invar_expect(ctx, SIGABRT);
  return vec_remove(*v, i);
}

/* A capacity whose size in bytes does not fit in size_t must be refused. */
INVAR_PROPERTY(reserve_overflow_aborts) {
  int  **v = genvec(ctx);
  size_t n = SIZE_MAX - invar_draw_u32(ctx);
  if (invar_draw_bool(ctx)) n = SIZE_MAX / sizeof(int) + 1;

  invar_expect(ctx, SIGABRT);
  vec_reserve(*v, n);

  return false;
}

static const struct invar_property props[] = {
    INVAR_PROP(model_agrees),
    INVAR_PROP(reserve_promise),
    INVAR_PROP(null_is_empty, .trials = 1),
    INVAR_PROP(destroy_is_null),
    INVAR_PROP(expressions),
    INVAR_PROP(pop_empty_aborts),
    INVAR_PROP(insert_past_end_aborts),
    INVAR_PROP(remove_past_end_aborts),
    INVAR_PROP(reserve_overflow_aborts),
    {0},
};

static const struct invar_specification spec = {
    .name  = "vec",
    .props = props,
    .cfg   = {.timeout = 1},
};

INVAR_VERIFY(&spec)
