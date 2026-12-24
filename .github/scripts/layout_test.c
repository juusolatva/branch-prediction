/* Stage 4 development harness; no PMU or Python dependency at runtime. */
#define _DEFAULT_SOURCE
#if defined(__linux__) && defined(__ELF__) && defined(__LP64__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && \
    (defined(__x86_64__) || defined(__aarch64__))
#  include <sys/mman.h>
#  include <sys/types.h>
static void *layout_test_mmap(size_t, int);
static int layout_test_mprotect(void *, size_t, int);
static int layout_test_munmap(void *, size_t);
/* The other arguments are those of any anonymous private mapping. */
#  define LAYOUT_MMAP(address, size, protection, flags, fd, offset) layout_test_mmap(size, protection)
#  define LAYOUT_MPROTECT layout_test_mprotect
#  define LAYOUT_MUNMAP layout_test_munmap
#endif
#define main benchmark_main
#undef _DEFAULT_SOURCE
#include "../../branch_bench.c"
#undef main
#include <assert.h>

#if LAYOUT_EXEC
static int mapping_failure;
static unsigned live_mappings;
extern int layout_abi(void *, u64);

static void *layout_test_mmap(size_t size_arg, int protection)
{
    assert(protection == (PROT_READ | PROT_WRITE));
    if (mapping_failure == 1) { errno = EPERM; return MAP_FAILED; }
    void *p = mmap(NULL, size_arg, protection, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p != MAP_FAILED) live_mappings++;
    return p;
}

static int layout_test_mprotect(void *address, size_t size_arg, int protection)
{
    assert(protection == (PROT_READ | PROT_EXEC));
    if (mapping_failure == 2) { errno = EACCES; return -1; }
    return mprotect(address, size_arg, protection);
}

static int layout_test_munmap(void *address, size_t size_arg)
{
    assert(live_mappings);
    const int result = munmap(address, size_arg);
    assert(result == 0);
    live_mappings--;
    return result;
}
#endif

static size_t *make_order(size_t n, int permuted)
{
    size_t *order = malloc(n * sizeof *order);
    assert(order);
    for (size_t i = 0; i < n; i++) order[i] = i;
    /* A deterministic shuffle of nodes 1..N-1, leaving entry node zero fixed. */
    rng_state = 0x123456789abcdef0ULL;
    if (permuted)
        for (size_t i = n - 1; i > 1; i--) {
            const size_t j = 1 + (size_t)rng_below(i);
            const size_t tmp = order[i]; order[i] = order[j]; order[j] = tmp;
        }
    return order;
}

/* A layout being tested: its spec, geometry and emitted bytes. */
typedef struct {
    LayoutSpec s;
    LayoutInfo g;
    u8        *data;
} Fixture;

static Fixture new_fixture(LayoutSpec s)
{
    Fixture x;
    x.s = s;
    assert(layout_geometry(&x.s, &x.g) == LAYOUT_OK);
    x.data = malloc(x.g.bytes);
    assert(x.data);
    return x;
}

static LayoutStatus emit(Fixture *x, const size_t *order)
{
    return layout_emit(&x->s, order, (LayoutBuffer){ x->data, x->g.bytes }, &x->g);
}

static LayoutStatus validate(const Fixture *x)
{
    return layout_validate(&x->s, x->data, x->g.bytes);
}

/* Overwrites the first site with a branch of `kind` to `target`. */
static LayoutStatus patch_site(Fixture *x, int kind, size_t target)
{
    return layout_branch(x->data, x->s.arch, (LayoutBranch){ kind, x->g.nodes_offset, target });
}

/* The rejected orders repeat a site, name one that does not
 * exist, and do not start at site 0. */
static void invalid_orders(Fixture *x, const size_t *order)
{
    static const size_t bad[][4] = { { 0, 2, 1, 1 }, { 0, 2, 1, 4 }, { 1, 2, 1, 3 } };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) assert(emit(x, bad[i]) == LAYOUT_ORDER);
    /* Kinds that fall through take only the sequential order. */
    x->s.kind = LAYOUT_NOT_TAKEN;
    assert(emit(x, order) == LAYOUT_ORDER);
    x->s.kind = LAYOUT_FILL;
    assert(emit(x, order) == LAYOUT_ORDER);
    x->s.kind = LAYOUT_JUMP;
}

static void invalid_sizes(Fixture *x, const size_t *order)
{
    assert(emit(x, order) == LAYOUT_OK);
    assert(validate(x) == LAYOUT_OK);
    assert(layout_validate(&x->s, x->data, x->g.bytes - 1) == LAYOUT_BYTES);
    assert(layout_validate(&x->s, NULL, x->g.bytes) == LAYOUT_BYTES);
    const LayoutBuffer small = { x->data, x->g.bytes - 1 };
    assert(layout_emit(&x->s, order, small, &x->g) == LAYOUT_RANGE);
}

/* A fill site with changed bytes, or turned into a branch, is rejected. */
static void invalid_fill(int arch)
{
    static const size_t sequential[] = {0, 1, 2, 3};
    Fixture x = new_fixture((LayoutSpec){ arch, LAYOUT_FILL, 4, 16, 0 });
    assert(emit(&x, sequential) == LAYOUT_OK);
    assert(validate(&x) == LAYOUT_OK);
    u8 *copy = malloc(x.g.bytes);   /* NULL order means sequential: the same bytes */
    assert(copy);
    memcpy(copy, x.data, x.g.bytes);
    assert(emit(&x, NULL) == LAYOUT_OK);
    assert(memcmp(copy, x.data, x.g.bytes) == 0);
    free(copy);
    x.data[x.g.nodes_offset + 1] ^= 1;
    assert(validate(&x) == LAYOUT_BYTES);
    assert(emit(&x, sequential) == LAYOUT_OK);
    assert(patch_site(&x, LAYOUT_NOT_TAKEN, x.g.nodes_offset + x.s.spacing) == LAYOUT_OK);
    assert(validate(&x) == LAYOUT_BYTES);
    free(x.data);
}

/* Re-decode mutations: wrong target, cycle, changed instruction/padding. */
static void corrupted_graphs(Fixture *x, const size_t *order)
{
    const int arm = x->s.arch == LAYOUT_ARM;
    assert(emit(x, order) == LAYOUT_OK);
    assert(patch_site(x, LAYOUT_JUMP, x->g.nodes_offset + 1) == (arm ? LAYOUT_RANGE : LAYOUT_OK));
    if (!arm) assert(validate(x) == LAYOUT_BYTES);
    assert(emit(x, order) == LAYOUT_OK);
    assert(patch_site(x, LAYOUT_JUMP, x->g.nodes_offset) == LAYOUT_OK);
    assert(validate(x) == LAYOUT_BYTES);
    assert(emit(x, order) == LAYOUT_OK);
    x->data[x->g.setup] ^= 1;
    assert(validate(x) == LAYOUT_BYTES);
    assert(emit(x, order) == LAYOUT_OK);
    x->data[x->g.nodes_offset + 8] ^= 1;
    assert(validate(x) == LAYOUT_BYTES);
    LayoutMapping mapping;
    assert(layout_map(&x->s, x->data, x->g.bytes, &mapping) == LAYOUT_BYTES);
    assert(!mapping.base);
    assert(!mapping.call);
}

/* Site executions and generated branches of `traversals` traversals. */
static void expect_work(const LayoutSpec *s, u64 traversals, u64 sites, u64 branches)
{
    u64 got_sites;
    u64 got_branches;
    assert(layout_work(s, traversals, &got_sites, &got_branches) == LAYOUT_OK);
    assert(got_sites == sites);
    assert(got_branches == branches);
}

static void work_totals(int arch)
{
    const LayoutSpec fill = { arch, LAYOUT_FILL, 4, 16, 0 };
    const LayoutSpec jump = { arch, LAYOUT_JUMP, 4, 16, 0 };
    u64 sites;
    u64 branches;
    expect_work(&fill, 7, 28, 16);
    expect_work(&jump, 0, 0, 3);
    expect_work(&jump, 7, 28, 44);
    assert(layout_work(&jump, UINT64_MAX, &sites, &branches) == LAYOUT_RANGE);
}

static void invalid_specs(int arch)
{
    const LayoutSpec bad[] = {
        { arch, LAYOUT_FILL + 1, 4, 16, 0 },
        { arch, LAYOUT_JUMP, 0, 16, 0 },
        { arch, LAYOUT_JUMP, SIZE_MAX, 16, 0 },
        { arch, LAYOUT_JUMP, 4, 4, 0 },
        { arch, LAYOUT_JUMP, 4, SIZE_MAX, 0 },
        { arch, LAYOUT_JUMP, 4, 16, 64 },
    };
    LayoutInfo g;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        assert(layout_geometry(&bad[i], &g) == LAYOUT_CONFIG);
}

/* What only A64 rejects: unaligned placements and its branches' ranges. */
static void invalid_arm(Fixture *x)
{
    const LayoutSpec unaligned = { LAYOUT_ARM, LAYOUT_JUMP, 4, 16, 1 };
    const LayoutBranch far[] = {
        { LAYOUT_TAKEN, 0, 1u << 20 }, { LAYOUT_JUMP, 0, LAYOUT_MAX_BYTES + 4 },
    };
    LayoutInfo g;
    assert(layout_geometry(&unaligned, &g) == LAYOUT_CONFIG);
    for (int i = 0; i < 2; i++) assert(layout_branch(x->data, LAYOUT_ARM, far[i]) == LAYOUT_RANGE);
}

static void invalid_inputs(int arch)
{
    static const size_t order[] = {0, 2, 1, 3};
    Fixture x = new_fixture((LayoutSpec){ arch, LAYOUT_JUMP, 4, 16, 0 });
    invalid_sizes(&x, order);
    invalid_orders(&x, order);
    corrupted_graphs(&x, order);
    if (arch == LAYOUT_ARM) invalid_arm(&x);
    free(x.data);
    invalid_fill(arch);
    work_totals(arch);
    invalid_specs(arch);
}

/* A mapping that fails holds nothing. */
static LayoutStatus failed_map(const Fixture *x, LayoutMapping *mapping)
{
    const LayoutStatus status = layout_map(&x->s, x->data, x->g.bytes, mapping);
    assert(!mapping->base);
    assert(!mapping->call);
#if LAYOUT_EXEC
    assert(!live_mappings);
#endif
    return status;
}

#if LAYOUT_EXEC
static void native_mapping_errors(const Fixture *x, LayoutMapping *mapping)
{
    mapping_failure = 1;
    assert(failed_map(x, mapping) == LAYOUT_MAP_FAILED);
    mapping_failure = 2;
    const LayoutStatus status = failed_map(x, mapping);
    assert(status == LAYOUT_PROTECT_FAILED || status == LAYOUT_MAP_FAILED);
    mapping_failure = 0;
}
#endif

static void mapping_errors(int arch)
{
    static const size_t order[] = {0};
    Fixture x = new_fixture((LayoutSpec){ arch, LAYOUT_JUMP, 1, 8, 0 });
    assert(emit(&x, order) == LAYOUT_OK);
    LayoutMapping mapping;
#if LAYOUT_EXEC
    if (layout_native(arch)) native_mapping_errors(&x, &mapping);
    else
#endif
        assert(failed_map(&x, &mapping) == LAYOUT_UNSUPPORTED);
    layout_unmap(&mapping);
    layout_unmap(&mapping);
    free(x.data);
}

/* One dumped layout: what was emitted and how its execution ended. */
typedef struct {
    const char   *directory;
    unsigned      id;
    size_t       *order;
    LayoutStatus  status;
    LayoutMapping mapping;
} Dump;

/* Creates DIRECTORY/layout-ID.SUFFIX, which must not exist. */
static FILE *create_dump(const Dump *d, const char *suffix)
{
    char path[4096];
    const int length = snprintf(path, sizeof path, "%s/layout-%03u.%s", d->directory, d->id, suffix);
    assert(length > 0);
    assert((size_t)length < sizeof path);
    const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    FILE *f = fdopen(fd, "wb");
    assert(f);
    return f;
}

/* The layout's bytes. */
static void write_code(const Dump *d, const Fixture *x)
{
    FILE *f = create_dump(d, "bin");
    assert(fwrite(x->data, 1, x->g.bytes, f) == x->g.bytes);
    assert(fclose(f) == 0);
}

/* Metadata up to the entry address: the spec, its geometry and how the
 * execution ended. */
static void write_geometry(FILE *f, const Fixture *x, const Dump *d)
{
    const LayoutSpec *s = &x->s;
    const LayoutInfo *g = &x->g;
    const int x86 = s->arch == LAYOUT_X86;
    fprintf(f, "{\"schema\":2,\"arch\":\"%s\",\"kind\":%d,\"nodes\":%zu,\"spacing\":%zu,"
               "\"placement\":%zu,\"code_bytes\":%zu,\"nodes_offset\":%zu,\"setup\":%zu,"
               "\"tail\":%zu,\"exit\":%zu,\"alignment_policy\":\"explicit-bytes-no-assembler-padding\","
               "\"entry_guard\":\"%s\",\"protection\":\"rw-to-rx\",\"execution_status\":\"%s\","
               "\"runtime_entry\":", x86 ? "x86_64" : "aarch64", s->kind,
               s->nodes, s->spacing, s->placement, g->bytes, g->nodes_offset, g->setup, g->tail,
               g->exit, x86 ? "endbr64" : "bti-c", layout_status(d->status));
    if (d->mapping.base) fprintf(f, "\"0x%" PRIxPTR "\"", (uintptr_t)d->mapping.base);
    else fputs("null", f);
}

static void write_execution(FILE *f, const Fixture *x, const Dump *d)
{
    const LayoutSpec *s = &x->s;
    const int ran = d->status == LAYOUT_OK;
    u64 tested, branches;
    assert(layout_work(s, 7, &tested, &branches) == LAYOUT_OK);
    fprintf(f, ",\"traversals\":7,\"tested_sites\":%" PRIu64 ",\"tested_branches\":%" PRIu64
               ",\"generated_branches\":%" PRIu64 ",\"mapped_bytes\":%zu,\"page_size\":%ld,\"abi\":\"%s\","
               "\"abi_checked\":%s,\"result\":", tested, s->kind == LAYOUT_FILL ? 0 : tested, branches,
               d->mapping.extent, sysconf(_SC_PAGESIZE), s->arch == LAYOUT_X86 ? "sysv-amd64" : "aapcs64",
               ran ? "true" : "false");
    fputs(ran ? "7" : "null", f);
}

static void write_metadata(const Dump *d, const Fixture *x)
{
    FILE *f = create_dump(d, "json");
    write_geometry(f, x, d);
    write_execution(f, x, d);
    fputs(",\"order\":[", f);
    for (size_t i = 0; i < x->s.nodes; i++) fprintf(f, "%s%zu", i ? "," : "", d->order[i]);
    fputs("]}\n", f);
    assert(fclose(f) == 0);
}

/* Runs a mapped layout under the ABI checks; one that is not mapped must
 * say why. */
static void check_execution(const Dump *d)
{
    if (d->status != LAYOUT_OK) {
        assert(d->status == LAYOUT_UNSUPPORTED || d->status == LAYOUT_MAP_FAILED ||
               d->status == LAYOUT_PROTECT_FAILED);
        return;
    }
#if LAYOUT_EXEC
    static const u64 traversals[] = { 0, 1, 7 };
    for (int i = 0; i < 3; i++) assert(layout_abi(d->mapping.base, traversals[i]) == 0);
#endif
}

/* Emits, validates, maps, runs and dumps a layout as the next id. */
static void exercise(Dump *d, LayoutSpec s, int permuted)
{
    Fixture x = new_fixture(s);
    d->order = make_order(s.nodes, permuted);
    assert(emit(&x, d->order) == LAYOUT_OK);
    assert(validate(&x) == LAYOUT_OK);
    d->status = layout_map(&x.s, x.data, x.g.bytes, &d->mapping);
    check_execution(d);
    write_code(d, &x);
    write_metadata(d, &x);
    layout_unmap(&d->mapping);
    free(x.data);
    free(d->order);
    d->id++;
}

/* Every kind of 16 sites at one spacing and placement, jumps also in a
 * permuted order. */
static void exercise_kinds(Dump *d, LayoutSpec s)
{
    for (s.kind = LAYOUT_JUMP; s.kind <= LAYOUT_FILL; s.kind++) {
        exercise(d, s, 0);
        if (s.kind == LAYOUT_JUMP) exercise(d, s, 1);
    }
}

/* The smallest layout, and the largest of each kind. */
static void exercise_edges(Dump *d, int arch)
{
    exercise(d, (LayoutSpec){arch, LAYOUT_JUMP, 1, 8, 0}, 0);
    exercise(d, (LayoutSpec){arch, LAYOUT_JUMP, LAYOUT_MAX_NODES, 64, 48}, 1);
    exercise(d, (LayoutSpec){arch, LAYOUT_TAKEN, LAYOUT_MAX_NODES, 64, 0}, 0);
    exercise(d, (LayoutSpec){arch, LAYOUT_NOT_TAKEN, LAYOUT_MAX_NODES, 64, 16}, 0);
    exercise(d, (LayoutSpec){arch, LAYOUT_FILL, LAYOUT_MAX_NODES, 64, 32}, 0);
}

/* The architecture a name selects, or 0. */
static int parse_arch(const char *name)
{
    if (!strcmp(name, "x86_64")) return LAYOUT_X86;
    return strcmp(name, "aarch64") ? 0 : LAYOUT_ARM;
}

int main(int argc, char **argv)
{
    const int arch = argc == 3 ? parse_arch(argv[2]) : 0;
    if (!arch) {
        fprintf(stderr, "Usage: %s DUMP_DIRECTORY x86_64|aarch64\n", argv[0]);
        return 1;
    }
    invalid_inputs(LAYOUT_X86); invalid_inputs(LAYOUT_ARM);
    mapping_errors(LAYOUT_X86); mapping_errors(LAYOUT_ARM);
    Dump d = { argv[1], 0, NULL, LAYOUT_OK, { NULL, 0, NULL } };
    for (size_t spacing = 8; spacing <= 64; spacing *= 2)
        for (size_t placement = 0; placement < 64; placement += 16)
            exercise_kinds(&d, (LayoutSpec){arch, LAYOUT_JUMP, 16, spacing, placement});
    exercise_edges(&d, arch);
#if LAYOUT_EXEC
    assert(live_mappings == 0);
#endif
    printf("ok   %u layouts: emit, restricted graph validation, ABI/result execution or explicit skip\n", d.id);
    puts("ok   invalid inputs, graph corruption, work overflow and executable mapping failure paths");
    return 0;
}
