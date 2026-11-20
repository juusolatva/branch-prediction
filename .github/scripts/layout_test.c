/* Stage 4 development harness; no PMU or Python dependency at runtime. */
#define _DEFAULT_SOURCE
#if defined(__linux__) && defined(__ELF__) && defined(__LP64__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && \
    (defined(__x86_64__) || defined(__aarch64__))
#  include <sys/mman.h>
#  include <sys/types.h>
static void *layout_test_mmap(void *, size_t, int, int, int, off_t);
static int layout_test_mprotect(void *, size_t, int);
static int layout_test_munmap(void *, size_t);
#  define LAYOUT_MMAP layout_test_mmap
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

static void *layout_test_mmap(void *address, size_t size_arg, int protection, int flags, int fd, off_t offset)
{
    assert(protection == (PROT_READ | PROT_WRITE));
    if (mapping_failure == 1) { errno = EPERM; return MAP_FAILED; }
    void *p = mmap(address, size_arg, protection, flags, fd, offset);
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

static void invalid_inputs(int arch)
{
    LayoutSpec s = { arch, LAYOUT_JUMP, 4, 16, 0 };
    LayoutInfo g;
    assert(layout_geometry(&s, &g) == LAYOUT_OK);
    u8 *data = malloc(g.bytes);
    assert(data);
    size_t order[] = {0, 2, 1, 3};
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes - 1) == LAYOUT_BYTES);
    assert(layout_validate(&s, NULL, g.bytes) == LAYOUT_BYTES);
    assert(layout_emit(&s, order, data, g.bytes - 1, &g) == LAYOUT_RANGE);
    order[3] = 1;
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_ORDER);
    order[3] = 4;
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_ORDER);
    order[3] = 3; order[0] = 1;
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_ORDER);
    order[0] = 0;
    s.kind = LAYOUT_NOT_TAKEN;
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_ORDER);
    s.kind = LAYOUT_FILL;
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_ORDER);
    /* A fill site with changed bytes, or turned into a branch, is rejected. */
    const size_t sequential[] = {0, 1, 2, 3};
    assert(layout_emit(&s, sequential, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_OK);
    {   /* NULL order means sequential: the same bytes */
        u8 *copy = malloc(g.bytes);
        assert(copy);
        memcpy(copy, data, g.bytes);
        assert(layout_emit(&s, NULL, data, g.bytes, &g) == LAYOUT_OK);
        assert(memcmp(copy, data, g.bytes) == 0);
        free(copy);
    }
    data[g.nodes_offset + 1] ^= 1;
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    assert(layout_emit(&s, sequential, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_branch(data, arch, g.nodes_offset, g.nodes_offset + s.spacing, LAYOUT_NOT_TAKEN) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    u64 fill_sites, fill_branches;
    assert(layout_work(&s, 7, &fill_sites, &fill_branches) == LAYOUT_OK && fill_sites == 28 && fill_branches == 16);
    s.kind = LAYOUT_FILL + 1;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    s.kind = LAYOUT_JUMP;
    assert(layout_geometry(&s, &g) == LAYOUT_OK);
    /* Re-decode mutations: wrong target, cycle, changed instruction/padding. */
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_branch(data, arch, g.nodes_offset, g.nodes_offset + 1, LAYOUT_JUMP) ==
           (arch == LAYOUT_ARM ? LAYOUT_RANGE : LAYOUT_OK));
    if (arch == LAYOUT_X86) assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_branch(data, arch, g.nodes_offset, g.nodes_offset, LAYOUT_JUMP) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    data[g.setup] ^= 1;
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    data[g.nodes_offset + 8] ^= 1;
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_BYTES);
    LayoutMapping mapping;
    assert(layout_map(&s, data, g.bytes, &mapping) == LAYOUT_BYTES);
    assert(!mapping.base && !mapping.call);
    u64 tested, branches;
    assert(layout_work(&s, 0, &tested, &branches) == LAYOUT_OK && tested == 0 && branches == 3);
    assert(layout_work(&s, 7, &tested, &branches) == LAYOUT_OK && tested == 28 && branches == 44);
    assert(layout_work(&s, UINT64_MAX, &tested, &branches) == LAYOUT_RANGE);
    s.nodes = 0;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    s.nodes = SIZE_MAX;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    s.nodes = 4; s.spacing = 4;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    s.spacing = SIZE_MAX;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    s.spacing = 16; s.placement = 64;
    assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
    if (arch == LAYOUT_ARM) {
        s.placement = 1;
        assert(layout_geometry(&s, &g) == LAYOUT_CONFIG);
        assert(layout_branch(data, arch, 0, 1u << 20, LAYOUT_TAKEN) == LAYOUT_RANGE);
        assert(layout_branch(data, arch, 0, LAYOUT_MAX_BYTES + 4, LAYOUT_JUMP) == LAYOUT_RANGE);
    }
    free(data);
}

static void mapping_errors(int arch)
{
    LayoutSpec s = { arch, LAYOUT_JUMP, 1, 8, 0 };
    LayoutInfo g;
    assert(layout_geometry(&s, &g) == LAYOUT_OK);
    u8 *data = malloc(g.bytes);
    assert(data);
    const size_t order[] = {0};
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    LayoutMapping mapping;
#if LAYOUT_EXEC
    if (layout_native(arch)) {
        mapping_failure = 1;
        assert(layout_map(&s, data, g.bytes, &mapping) == LAYOUT_MAP_FAILED);
        assert(!mapping.base && !mapping.call && !live_mappings);
        mapping_failure = 2;
        const LayoutStatus status = layout_map(&s, data, g.bytes, &mapping);
        assert(status == LAYOUT_PROTECT_FAILED || status == LAYOUT_MAP_FAILED);
        assert(!mapping.base && !mapping.call && !live_mappings);
        mapping_failure = 0;
    } else
#endif
    {
        assert(layout_map(&s, data, g.bytes, &mapping) == LAYOUT_UNSUPPORTED);
    }
    layout_unmap(&mapping);
    layout_unmap(&mapping);
    free(data);
}

static void write_dump(const char *directory, unsigned id, const LayoutSpec *s,
                       const size_t *order, const LayoutInfo *g, const u8 *data,
                       LayoutStatus status, const LayoutMapping *mapping)
{
    char path[4096];
    const int length = snprintf(path, sizeof path, "%s/layout-%03u.bin", directory, id);
    assert(length > 0 && (size_t)length < sizeof path);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    FILE *f = fdopen(fd, "wb");
    assert(f);
    assert(fwrite(data, 1, g->bytes, f) == g->bytes);
    assert(fclose(f) == 0);
    const int meta_length = snprintf(path, sizeof path, "%s/layout-%03u.json", directory, id);
    assert(meta_length == length + 1 && (size_t)meta_length < sizeof path);
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    f = fdopen(fd, "w");
    assert(f);
    fprintf(f, "{\"schema\":2,\"arch\":\"%s\",\"kind\":%d,\"nodes\":%zu,\"spacing\":%zu,"
               "\"placement\":%zu,\"code_bytes\":%zu,\"nodes_offset\":%zu,\"setup\":%zu,"
               "\"tail\":%zu,\"exit\":%zu,\"alignment_policy\":\"explicit-bytes-no-assembler-padding\","
               "\"entry_guard\":\"%s\",\"protection\":\"rw-to-rx\",\"execution_status\":\"%s\","
               "\"runtime_entry\":", s->arch == LAYOUT_X86 ? "x86_64" : "aarch64", s->kind,
               s->nodes, s->spacing, s->placement, g->bytes, g->nodes_offset, g->setup, g->tail,
               g->exit, s->arch == LAYOUT_X86 ? "endbr64" : "bti-c", layout_status(status));
    if (mapping->base) fprintf(f, "\"0x%" PRIxPTR "\"", (uintptr_t)mapping->base);
    else fputs("null", f);
    const long page_size = sysconf(_SC_PAGESIZE);
    u64 tested, branches;
    assert(layout_work(s, 7, &tested, &branches) == LAYOUT_OK);
    fprintf(f, ",\"traversals\":7,\"tested_sites\":%" PRIu64 ",\"tested_branches\":%" PRIu64
               ",\"generated_branches\":%" PRIu64 ",\"mapped_bytes\":%zu,\"page_size\":%ld,\"abi\":\"%s\","
               "\"abi_checked\":%s,\"result\":", tested, s->kind == LAYOUT_FILL ? 0 : tested, branches,
               mapping->extent, page_size, s->arch == LAYOUT_X86 ? "sysv-amd64" : "aapcs64",
               status == LAYOUT_OK ? "true" : "false");
    fputs(status == LAYOUT_OK ? "7" : "null", f);
    fputs(",\"order\":[", f);
    for (size_t i = 0; i < s->nodes; i++) fprintf(f, "%s%zu", i ? "," : "", order[i]);
    fputs("]}\n", f);
    assert(fclose(f) == 0);
}

static void exercise(const char *directory, unsigned id, LayoutSpec s, int permuted)
{
    LayoutInfo g;
    assert(layout_geometry(&s, &g) == LAYOUT_OK);
    size_t *order = make_order(s.nodes, permuted);
    u8 *data = malloc(g.bytes);
    assert(data);
    assert(layout_emit(&s, order, data, g.bytes, &g) == LAYOUT_OK);
    assert(layout_validate(&s, data, g.bytes) == LAYOUT_OK);
    LayoutMapping mapping;
    const LayoutStatus status = layout_map(&s, data, g.bytes, &mapping);
    assert(status == LAYOUT_OK || status == LAYOUT_UNSUPPORTED ||
           status == LAYOUT_MAP_FAILED || status == LAYOUT_PROTECT_FAILED);
#if LAYOUT_EXEC
    if (status == LAYOUT_OK) {
        assert(layout_abi(mapping.base, 0) == 0);
        assert(layout_abi(mapping.base, 1) == 0);
        assert(layout_abi(mapping.base, 7) == 0);
    }
#endif
    write_dump(directory, id, &s, order, &g, data, status, &mapping);
    layout_unmap(&mapping);
    free(data); free(order);
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "x86_64") && strcmp(argv[2], "aarch64"))) {
        fprintf(stderr, "Usage: %s DUMP_DIRECTORY x86_64|aarch64\n", argv[0]);
        return 1;
    }
    invalid_inputs(LAYOUT_X86); invalid_inputs(LAYOUT_ARM);
    mapping_errors(LAYOUT_X86); mapping_errors(LAYOUT_ARM);
    const int arch = !strcmp(argv[2], "x86_64") ? LAYOUT_X86 : LAYOUT_ARM;
    unsigned id = 0;
    for (size_t spacing = 8; spacing <= 64; spacing *= 2)
        for (size_t placement = 0; placement < 64; placement += 16)
            for (int kind = LAYOUT_JUMP; kind <= LAYOUT_FILL; kind++) {
                LayoutSpec s = {arch, kind, 16, spacing, placement};
                exercise(argv[1], id++, s, 0);
                if (kind == LAYOUT_JUMP) exercise(argv[1], id++, s, 1);
            }
    const LayoutSpec edge[] = {
        {arch, LAYOUT_JUMP, 1, 8, 0},
        {arch, LAYOUT_JUMP, LAYOUT_MAX_NODES, 64, 48},
        {arch, LAYOUT_TAKEN, LAYOUT_MAX_NODES, 64, 0},
        {arch, LAYOUT_NOT_TAKEN, LAYOUT_MAX_NODES, 64, 16},
        {arch, LAYOUT_FILL, LAYOUT_MAX_NODES, 64, 32}
    };
    for (size_t i = 0; i < sizeof edge / sizeof edge[0]; i++) exercise(argv[1], id++, edge[i], i == 1);
#if LAYOUT_EXEC
    assert(live_mappings == 0);
#endif
    printf("ok   %u layouts: emit, restricted graph validation, ABI/result execution or explicit skip\n", id);
    puts("ok   invalid inputs, graph corruption, work overflow and executable mapping failure paths");
    return 0;
}
