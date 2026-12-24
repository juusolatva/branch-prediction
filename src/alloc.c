/* src/alloc.c — Allocation that ends the run on failure.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* The benchmark cannot go on without its buffers, so these print why and
 * exit instead of returning NULL. */
static void *xmalloc(size_t bytes)
{
    void *p = malloc(bytes);
    if (!p) { perror("malloc"); exit(1); }
    return p;
}

/* n zeroed items; room for one when n is 0, so the result is never NULL. */
static void *xcalloc(size_t n, size_t item)
{
    void *p = calloc(n ? n : 1, item);
    if (!p) { perror("calloc"); exit(1); }
    return p;
}

static void *xrealloc(void *old, size_t bytes)
{
    void *p = realloc(old, bytes);
    if (!p) { perror("realloc"); exit(1); }
    return p;
}
