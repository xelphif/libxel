/*
 * invar specification for vec.
 *
 * A vector is a pair (s, c) of a finite sequence s and a capacity c, where
 * |s| <= c always holds. We compare vec against a plain array, `struct model`,
 * which plays the role of s.
 */

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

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

static void minsert(struct model *m, size_t i, int x) {
  memmove(m->s + i + 1, m->s + i, (m->len++ - i) * sizeof(int));
  m->s[i] = x;
}

static int mremove(struct model *m, size_t i) {
  int x = m->s[i];
  memmove(m->s + i, m->s + i + 1, (--m->len - i) * sizeof(int));
  return x;
}

/* The invariant, |s| <= c. */
static bool valid(int *v) { return vec_len(v) <= vec_cap(v); }

/* Equality of contents, ignoring capacity. */
static bool same(int *v, const struct model *m) {
  if (vec_len(v) != m->len) return false;

  for (size_t i = 0; i < m->len; i++)
    if (v[i] != m->s[i]) return false;

  return true;
}

/* grow(need): capacity may only change if `need` does not already fit. The new
 * capacity is unspecified beyond being large enough, so the model adopts it. */
static bool grown(int *v, struct model *m, size_t need) {
  size_t cap = vec_cap(v);
  bool   ok  = need <= m->cap ? cap == m->cap : cap >= need;

  m->cap = cap;

  return ok;
}

/*
 * Generators
 */

/* Holds the vector for invar_defer, since growing moves the buffer. */
struct handle {
  int *v;
};

static void hfree(void *ptr) {
  struct handle *h = ptr;
  vec_destroy(h->v);
  free(h);
}

static int genelem(struct invar_context *ctx) {
  return invar_draw_range(ctx, 0, 100);
}

/* Draw from [0, max], favoring both ends. */
static size_t genindex(struct invar_context *ctx, size_t max) {
  switch (invar_draw_range(ctx, 0, 3)) {
  case 0:
    return 0;
  case 1:
    return max;
  default:
    return invar_draw_range(ctx, 0, max);
  }
}

/* Construct a vector by pushing, starting from either a null vector or a size
 * hint. Small hints make |s| = c common. */
static INVAR_GENERATOR(struct handle *, genvec) {
  struct handle *h = malloc(sizeof(struct handle));
  h->v             = NULL;

  if (invar_draw_bool(ctx))
    vec_init_n(&h->v, (size_t)invar_draw_range(ctx, 0, 8));
  invar_defer(ctx, hfree, h);

  for (int i = 0; i < MAX_INIT && invar_draw_bernoulli(ctx, 85); i++)
    vec_push(h->v, genelem(ctx));

  invar_note(ctx, "%s with length %zu, capacity %zu",
             h->v ? "vector" : "null vector", vec_len(h->v), vec_cap(h->v));

  return h;
}

/* Fill `out` with at most MAX_CHUNK elements, returning the amount. */
static size_t genchunk(struct invar_context *ctx, int out[MAX_CHUNK]) {
  size_t n = invar_draw_range(ctx, 0, MAX_CHUNK);

  for (size_t i = 0; i < n; i++)
    out[i] = genelem(ctx);

  return n;
}

/*
 * Properties: model
 */

enum op {
  PUSH,
  POP,
  INSERT,
  REMOVE,
  SET,
  APPEND,
  TRUNCATE,
  RESIZE,
  CLEAR,
  RESERVE,
  SHRINK_TO,
  SHRINK_TO_FIT,
  OP_LEN,
};

/* Apply one legal operation to both the vector and the model. Returns false if
 * the operation's result or its effect on capacity is wrong. Operations which
 * need an element do nothing to an empty vector. */
static bool step(struct invar_context *ctx, struct handle *h, struct model *m) {
  enum op op = invar_draw_range(ctx, 0, OP_LEN - 1);
  size_t  n  = m->len;

  switch (op) {
  case PUSH: {
    int x = genelem(ctx);
    invar_note(ctx, "push %d", x);

    vec_push(h->v, x);
    m->s[m->len++] = x;

    return grown(h->v, m, n + 1);
  }
  case POP: {
    if (n == 0) return true;
    invar_note(ctx, "pop");

    int x = vec_pop(h->v);

    return x == m->s[--m->len] && grown(h->v, m, 0);
  }
  case INSERT: {
    size_t i = genindex(ctx, n);
    int    x = genelem(ctx);
    invar_note(ctx, "insert %d at %zu", x, i);

    vec_insert(h->v, i, x);
    minsert(m, i, x);

    return grown(h->v, m, n + 1);
  }
  case REMOVE: {
    if (n == 0) return true;
    size_t i = genindex(ctx, n - 1);
    invar_note(ctx, "remove at %zu", i);

    int x = vec_remove(h->v, i);

    return x == mremove(m, i) && grown(h->v, m, 0);
  }
  case SET: {
    if (n == 0) return true;
    size_t i = genindex(ctx, n - 1);
    int    x = genelem(ctx);
    invar_note(ctx, "set %zu to %d", i, x);

    h->v[i] = m->s[i] = x;

    return grown(h->v, m, 0);
  }
  case APPEND: {
    int    t[MAX_CHUNK];
    size_t k = genchunk(ctx, t);
    invar_note(ctx, "append %zu elements", k);

    vec_append(h->v, t, k);
    memcpy(m->s + n, t, k * sizeof(int));
    m->len += k;

    return grown(h->v, m, n + k);
  }
  case TRUNCATE: {
    size_t k = genindex(ctx, n + 1);
    invar_note(ctx, "truncate to %zu", k);

    (void)vec_truncate(h->v, k);
    m->len = k < n ? k : n;

    return grown(h->v, m, 0);
  }
  case RESIZE: {
    size_t k = genindex(ctx, n + MAX_CHUNK);
    invar_note(ctx, "resize to %zu", k);

    (void)vec_resize(h->v, k);
    if (vec_len(h->v) != k) return false;

    // vec leaves new elements indeterminate, so we give them values here.
    for (size_t i = n; i < k; i++)
      h->v[i] = m->s[i] = genelem(ctx);
    m->len = k;

    return grown(h->v, m, k);
  }
  case CLEAR: {
    invar_note(ctx, "clear");

    (void)vec_clear(h->v);
    m->len = 0;

    return grown(h->v, m, 0);
  }
  case RESERVE: {
    size_t k = invar_draw_range(ctx, 0, 2 * MAX_CHUNK);
    invar_note(ctx, "reserve %zu", k);

    vec_reserve(h->v, k);

    return grown(h->v, m, n + k);
  }
  case SHRINK_TO:
  case SHRINK_TO_FIT: {
    size_t k = op == SHRINK_TO ? genindex(ctx, m->cap + 1) : 0;

    if (op == SHRINK_TO) {
      invar_note(ctx, "shrink to %zu", k);
      vec_shrink_to(h->v, k);
    } else {
      invar_note(ctx, "shrink to fit");
      vec_shrink_to_fit(h->v);
    }

    size_t low = k > n ? k : n;
    if (low < m->cap) m->cap = low;

    return vec_cap(h->v) == m->cap;
  }
  default:
    return false;
  }
}

/* Every generated vector satisfies the invariant. */
INVAR_PROPERTY(gen_valid) { return valid(genvec(ctx)->v); }

/* The vector agrees with the model after each step of any legal sequence. */
INVAR_PROPERTY(model_agrees) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);

  for (int i = 0; i < MAX_OPS && invar_draw_bernoulli(ctx, 95); i++)
    if (!step(ctx, h, &m) || !valid(h->v) || !same(h->v, &m)) return false;

  return true;
}

/*
 * Properties: laws
 */

/* A hint is a lower bound on capacity, and the vector starts empty. */
INVAR_PROPERTY(init_empty) {
  size_t         n = invar_draw_range(ctx, 0, 100);
  struct handle *h = malloc(sizeof(struct handle));
  h->v             = NULL;

  vec_init_n(&h->v, n);
  invar_defer(ctx, hfree, h);

  return vec_is_empty(h->v) && vec_cap(h->v) >= n;
}

INVAR_PROPERTY(push_pop) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);
  int            x = genelem(ctx);

  vec_push(h->v, x);
  int y = vec_pop(h->v);

  return x == y && same(h->v, &m);
}

INVAR_PROPERTY(insert_remove) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);
  size_t         i = genindex(ctx, m.len);
  int            x = genelem(ctx);

  vec_insert(h->v, i, x);
  int y = vec_remove(h->v, i);

  return x == y && same(h->v, &m);
}

INVAR_PROPERTY(remove_insert) {
  struct handle *h = genvec(ctx);
  if (vec_is_empty(h->v)) vec_push(h->v, genelem(ctx));

  struct model m = snapshot(h->v);
  size_t       i = genindex(ctx, m.len - 1);

  int x = vec_remove(h->v, i);
  vec_insert(h->v, i, x);

  return same(h->v, &m);
}

/* push(x) is insert(|s|, x). */
INVAR_PROPERTY(push_is_insert) {
  struct handle *a = genvec(ctx), *b = genvec(ctx);
  int            x = genelem(ctx);

  // Give both vectors the same contents.
  (void)vec_clear(b->v);
  vec_append(b->v, a->v, vec_len(a->v));

  size_t n = vec_len(b->v);
  vec_push(a->v, x);
  vec_insert(b->v, n, x);

  struct model m = snapshot(a->v);

  return same(b->v, &m);
}

/* append(t) is a push for each element of t. */
INVAR_PROPERTY(append_is_pushes) {
  struct handle *a = genvec(ctx), *b = genvec(ctx);
  int            t[MAX_CHUNK];
  size_t         n = genchunk(ctx, t);

  (void)vec_clear(b->v);
  vec_append(b->v, a->v, vec_len(a->v));

  vec_append(a->v, t, n);
  for (size_t i = 0; i < n; i++)
    vec_push(b->v, t[i]);

  struct model m = snapshot(a->v);

  return same(b->v, &m);
}

/* truncate(j) then truncate(k) keeps the first min(|s|, j, k) elements. */
INVAR_PROPERTY(truncate_composes) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);
  size_t         j = genindex(ctx, m.len + 1), k = genindex(ctx, m.len + 1);

  invar_note(ctx, "truncate to %zu, then %zu", j, k);

  (void)vec_truncate(h->v, j);
  (void)vec_truncate(h->v, k);

  size_t min = j < k ? j : k;
  if (min < m.len) m.len = min;

  return same(h->v, &m);
}

/* After reserve(n), the next n pushes do not move the buffer. */
INVAR_PROPERTY(reserve_promise) {
  struct handle *h = genvec(ctx);
  size_t         n = invar_draw_range(ctx, 0, 64);

  vec_reserve(h->v, n);

  int   *v   = h->v;
  size_t cap = vec_cap(v);

  for (size_t i = 0; i < n; i++)
    vec_push(h->v, 0);

  return h->v == v && vec_cap(h->v) == cap;
}

/* Capacity zero is ordinary, and a push must still succeed. */
INVAR_PROPERTY(push_zero_capacity) {
  struct handle *h = malloc(sizeof(struct handle));
  h->v             = NULL;

  vec_init(&h->v);
  invar_defer(ctx, hfree, h);

  vec_shrink_to_fit(h->v);
  vec_push(h->v, 1);

  return vec_len(h->v) == 1 && valid(h->v) && h->v[0] == 1;
}

/* A null vector is empty, and stays null until there is something to store. */
INVAR_PROPERTY(null_is_empty) {
  int *v = NULL;

  vec_reserve(v, 0);
  vec_shrink_to_fit(v);
  vec_clear(v);
  vec_append(v, NULL, 0);

  bool ok = !vec_extend(v, 0) && !vec_resize(v, 0) && !vec_truncate(v, 0);
  int *p  = vec_peek(v);

  return ok && !v && !p && vec_is_empty(v) && vec_cap(v) == 0;
}

/* Destroying leaves a null vector, which can be destroyed or used again. */
INVAR_PROPERTY(destroy_is_null) {
  struct handle *h = genvec(ctx);

  vec_destroy(h->v);
  if (h->v) return false;
  vec_destroy(h->v);

  vec_push(h->v, 1);

  return vec_len(h->v) == 1 && h->v[0] == 1;
}

/*
 * Properties: macro arguments
 *   vec's operations are macros, so an argument that is an expression can be
 *   regrouped, or evaluated again after the length has changed.
 */

/* insert(|s|, x) where the index is written as vec_len(v). */
INVAR_PROPERTY(insert_expression) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);
  int            x = genelem(ctx);

  vec_insert(h->v, vec_len(h->v), x);
  minsert(&m, m.len, x);

  return same(h->v, &m);
}

/* remove(|s| - 1) where the index is written in terms of vec_len(v). */
INVAR_PROPERTY(remove_expression) {
  struct handle *h = genvec(ctx);
  vec_push(h->v, genelem(ctx));

  struct model m = snapshot(h->v);
  int          x = vec_remove(h->v, vec_len(h->v) - 1);

  return x == mremove(&m, m.len - 1) && same(h->v, &m);
}

/* push(|s|) where the element is written as vec_len(v). */
INVAR_PROPERTY(push_expression) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);

  vec_push(h->v, (int)vec_len(h->v));
  minsert(&m, m.len, m.len);

  return same(h->v, &m);
}

/* Append a copy of s, where the amount is written as vec_len(v). */
INVAR_PROPERTY(append_expression) {
  struct handle *h = genvec(ctx);
  struct model   m = snapshot(h->v);

  vec_append(h->v, m.s, vec_len(h->v));
  memcpy(m.s + m.len, m.s, m.len * sizeof(int));
  m.len *= 2;

  return same(h->v, &m);
}

/* extend(a + b) returns the first new element. */
INVAR_PROPERTY(extend_expression) {
  struct handle *h   = genvec(ctx);
  size_t         len = vec_len(h->v);
  size_t         a   = invar_draw_range(ctx, 0, 4);
  size_t         b   = invar_draw_range(ctx, 0, 4);

  invar_note(ctx, "extend by %zu + %zu", a, b);
  int *p = vec_extend(h->v, a + b);

  return p == h->v + len;
}

/*
 * Properties: returned pointers, as documented in vec.h
 */

/* extend returns the first new element. */
INVAR_PROPERTY(extend_result) {
  struct handle *h   = genvec(ctx);
  size_t         len = vec_len(h->v), n = invar_draw_range(ctx, 1, MAX_CHUNK);

  int *p = vec_extend(h->v, n);

  return p == h->v + len;
}

/* Whether p is the final element of v, or NULL if v is empty. */
static bool final(int *v, int *p) {
  return p == (vec_is_empty(v) ? NULL : v + vec_len(v) - 1);
}

INVAR_PROPERTY(peek_result) {
  struct handle *h = genvec(ctx);

  return final(h->v, vec_peek(h->v));
}

INVAR_PROPERTY(truncate_result) {
  struct handle *h = genvec(ctx);
  size_t         n = genindex(ctx, vec_len(h->v) + 1);

  invar_note(ctx, "truncate to %zu", n);
  int *p = vec_truncate(h->v, n);

  return final(h->v, p);
}

INVAR_PROPERTY(resize_result) {
  struct handle *h = genvec(ctx);
  size_t         n = genindex(ctx, vec_len(h->v) + MAX_CHUNK);

  invar_note(ctx, "resize to %zu", n);
  int *p = vec_resize(h->v, n);

  return vec_len(h->v) == n && final(h->v, p);
}

/*
 * Properties: illegal operations
 *   invar reports an abort as a failure, but here it is the expected outcome.
 *   We run the operation in a child of our own and check how it ended.
 */

/* Returns true only if fn(v, n) aborts, rather than returning, hanging, or
 * crashing some other way. */
static bool halts(void (*fn)(int *, size_t), int *v, size_t n) {
  pid_t pid = fork();
  if (pid < 0) exit(EXIT_FAILURE);

  if (pid == 0) {
    // Alarms are not inherited, so without this a hang would outlive the trial.
    alarm(1);
    if (!freopen("/dev/null", "w", stderr)) _exit(EXIT_FAILURE);

    fn(v, n);
    _exit(EXIT_SUCCESS);
  }

  int status;
  if (waitpid(pid, &status, 0) != pid) exit(EXIT_FAILURE);

  return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
}

static void do_init(int *, size_t n) {
  int *v = NULL;
  vec_init_n(&v, n);
}

static void do_pop(int *v, size_t) { (void)vec_pop(v); }
static void do_insert(int *v, size_t i) { vec_insert(v, i, 0); }
static void do_remove(int *v, size_t i) { (void)vec_remove(v, i); }
static void do_reserve(int *v, size_t n) { vec_reserve(v, n); }

INVAR_PROPERTY(pop_empty_halts) {
  struct handle *h = genvec(ctx);
  (void)vec_clear(h->v);

  return halts(do_pop, h->v, 0);
}

INVAR_PROPERTY(insert_past_end_halts) {
  struct handle *h = genvec(ctx);
  size_t         i = vec_len(h->v) + 1 + genindex(ctx, 255);

  return halts(do_insert, h->v, i);
}

INVAR_PROPERTY(remove_past_end_halts) {
  struct handle *h = genvec(ctx);
  size_t         i = vec_len(h->v) + genindex(ctx, 255);

  return halts(do_remove, h->v, i);
}

/* A capacity whose size in bytes does not fit in size_t must be refused. */
INVAR_PROPERTY(init_overflow_halts) {
  size_t n = SIZE_MAX / sizeof(int) + 1 + invar_draw_u32(ctx);
  invar_note(ctx, "init with %zu", n);

  return halts(do_init, NULL, n);
}

INVAR_PROPERTY(reserve_overflow_halts) {
  struct handle *h = genvec(ctx);
  size_t         n = SIZE_MAX - genindex(ctx, UINT32_MAX);
  if (invar_draw_bool(ctx)) n = SIZE_MAX / sizeof(int) + 1;

  invar_note(ctx, "reserve %zu", n);

  return halts(do_reserve, h->v, n);
}

static const struct invar_property props[] = {
    INVAR_PROP(gen_valid),
    INVAR_PROP(model_agrees, .trials = 1000),

    INVAR_PROP(init_empty),
    INVAR_PROP(push_pop),
    INVAR_PROP(insert_remove),
    INVAR_PROP(remove_insert),
    INVAR_PROP(push_is_insert),
    INVAR_PROP(append_is_pushes),
    INVAR_PROP(truncate_composes),
    INVAR_PROP(reserve_promise),
    // Draws nothing, so one trial is exhaustive and there is nothing to shrink.
    INVAR_PROP(push_zero_capacity, .trials = 1, .replays = -1),
    INVAR_PROP(null_is_empty, .trials = 1),
    INVAR_PROP(destroy_is_null),

    INVAR_PROP(push_expression),
    INVAR_PROP(append_expression),
    INVAR_PROP(insert_expression),
    INVAR_PROP(remove_expression),
    INVAR_PROP(extend_expression),

    INVAR_PROP(extend_result),
    INVAR_PROP(peek_result),
    INVAR_PROP(truncate_result),
    INVAR_PROP(resize_result),

    INVAR_PROP(pop_empty_halts),
    INVAR_PROP(insert_past_end_halts),
    INVAR_PROP(remove_past_end_halts),
    INVAR_PROP(init_overflow_halts),
    // The timeout must outlast the alarm in halts, and a hang shrinks slowly.
    INVAR_PROP(reserve_overflow_halts, .timeout = 2, .replays = -1),
    {0},
};

static const struct invar_specification spec = {
    .name  = "vec",
    .props = props,
    .cfg   = {.timeout = 1},
};

INVAR_VERIFY(&spec)
