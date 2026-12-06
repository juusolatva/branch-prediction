/* src/layout_emit.c — Generated layouts: emitter, validator and executable mappings.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  Generated layouts (Stage 4): a checked emitter of bounded x86-64 SysV
 *  and AArch64 AAPCS64 leaf functions, a separate restricted validator,
 *  and RW → RX executable mappings.  Test 7 measures them; the
 *  development harness .github/scripts/layout_test.c checks them, and
 *  .github/scripts/check_layout.py decodes its dumps independently.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */
#ifndef LAYOUT_MMAP
#  define LAYOUT_MMAP mmap
#  define LAYOUT_MPROTECT mprotect
#  define LAYOUT_MUNMAP munmap
#endif

enum { LAYOUT_X86 = 1, LAYOUT_ARM = 2 };
/* Site kinds: unconditional taken, conditional taken, conditional not
 * taken, and the fill control (a site-length nop, no branch). */
enum { LAYOUT_JUMP = 0, LAYOUT_TAKEN = 1, LAYOUT_NOT_TAKEN = 2, LAYOUT_FILL = 3 };
typedef enum {
    LAYOUT_OK, LAYOUT_CONFIG, LAYOUT_ORDER, LAYOUT_RANGE, LAYOUT_BYTES,
    LAYOUT_MEMORY, LAYOUT_UNSUPPORTED, LAYOUT_MAP_FAILED, LAYOUT_PROTECT_FAILED
} LayoutStatus;
#define LAYOUT_MAX_NODES 32768u
#define LAYOUT_MAX_BYTES (3u << 20)
typedef struct {
    int    arch;
    int    kind;
    size_t nodes;
    size_t spacing;
    size_t placement;
} LayoutSpec;
typedef struct {
    size_t nodes_offset;   /* site 0 */
    size_t setup;          /* flag setup before site 0 */
    size_t tail;           /* closure */
    size_t exit;           /* ret */
    size_t bytes;
} LayoutInfo;
typedef struct {
    void *base;
    size_t extent;
    u64 (*call)(u64);
} LayoutMapping;

static const char *layout_status(LayoutStatus status)
{
    static const char *const names[] = {
        "ok", "invalid-config", "invalid-order", "displacement-range", "invalid-bytes",
        "allocation-failed", "unsupported-backend", "mapping-failed", "protection-failed"
    };
    return names[status];
}

static LayoutStatus layout_geometry(const LayoutSpec *s, LayoutInfo *g)
{
    if ((s->arch != LAYOUT_X86 && s->arch != LAYOUT_ARM) ||
        s->kind < LAYOUT_JUMP || s->kind > LAYOUT_FILL ||
        !s->nodes || s->nodes > LAYOUT_MAX_NODES ||
        s->spacing < 8 || s->spacing > 64 || s->placement > 63 ||
        (s->arch == LAYOUT_ARM && (s->spacing % 4 || s->placement % 4)))
        return LAYOUT_CONFIG;
    g->nodes_offset = 64 + s->placement;
    g->setup = g->nodes_offset - (s->arch == LAYOUT_X86 ? 2 : 4);
    const size_t tail_size = s->arch == LAYOUT_X86 ? 18 : 20;
    if (s->nodes > (SIZE_MAX - g->nodes_offset - tail_size) / s->spacing)
        return LAYOUT_RANGE;
    g->tail = g->nodes_offset + s->nodes * s->spacing;
    g->bytes = g->tail + tail_size;
    g->exit = g->bytes - (s->arch == LAYOUT_X86 ? 1 : 4);
    return g->bytes <= LAYOUT_MAX_BYTES ? LAYOUT_OK : LAYOUT_RANGE;
}

/* Explicit little-endian access works on either emitting host. */
static void layout_put32(u8 *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) p[i] = (u8)(value >> (8 * i));
}

static uint32_t layout_get32(const u8 *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static LayoutStatus layout_branch(u8 *data, int arch, size_t at, size_t target, int kind)
{
    if (at > LAYOUT_MAX_BYTES || target > LAYOUT_MAX_BYTES) return LAYOUT_RANGE;
    const int length = kind == LAYOUT_JUMP ? 5 : 6;
    int64_t delta = (int64_t)target - (int64_t)at;
    if (arch == LAYOUT_X86) {
        delta -= length;
        if (delta < INT32_MIN || delta > INT32_MAX) return LAYOUT_RANGE;
        if (kind == LAYOUT_JUMP) data[at] = 0xe9;
        else { data[at] = 0x0f; data[at + 1] = kind == LAYOUT_TAKEN ? 0x84 : 0x85; }
        layout_put32(data + at + length - 4, (uint32_t)delta);
    } else {
        const unsigned bits = kind == LAYOUT_JUMP ? 26 : 19;
        const int64_t limit = (int64_t)1 << (bits - 1);
        if (delta % 4 || delta / 4 < -limit || delta / 4 >= limit) return LAYOUT_RANGE;
        const uint32_t imm = (uint32_t)(delta / 4) & (((uint32_t)1 << bits) - 1);
        const uint32_t cond = kind == LAYOUT_TAKEN ? 0 : 1;   /* B.EQ or B.NE */
        uint32_t code = 0x54000000u | (imm << 5) | cond;
        if (kind == LAYOUT_JUMP) code = 0x14000000u | imm;
        layout_put32(data + at, code);
    }
    return LAYOUT_OK;
}

/* A fill site: the not-taken site's length without a branch (x86 nopw
 * 0x0(%rax,%rax,1), six bytes; A64 nop). */
static const u8 layout_x86_fill[6] = { 0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00 };

static void layout_fill_site(u8 *data, int arch, size_t at)
{
    if (arch == LAYOUT_X86) memcpy(data + at, layout_x86_fill, sizeof layout_x86_fill);
    else layout_put32(data + at, 0xd503201fu);
}

/* Bytes of one site's instruction. */
static size_t layout_site_length(int arch, int kind)
{
    if (arch == LAYOUT_ARM) return 4;
    return kind == LAYOUT_JUMP ? 5 : 6;
}

/* Site visited i-th: order[i], or i for sequential order (NULL). */
static size_t layout_site(const size_t *order, size_t i)
{
    return order ? order[i] : i;
}

static LayoutStatus layout_check_order(const LayoutSpec *s, const size_t *order)
{
    if (!order) return LAYOUT_OK;   /* sequential: valid for every kind */
    if (order[0] != 0) return LAYOUT_ORDER;
    u8 *seen = calloc(s->nodes, 1);
    if (!seen) return LAYOUT_MEMORY;
    LayoutStatus status = LAYOUT_OK;
    for (size_t i = 0; i < s->nodes; i++) {
        if (order[i] >= s->nodes || seen[order[i]] ||
            ((s->kind == LAYOUT_NOT_TAKEN || s->kind == LAYOUT_FILL) && order[i] != i)) {
            status = LAYOUT_ORDER;
            break;
        }
        seen[order[i]] = 1;
    }
    free(seen);
    return status;
}

static LayoutStatus layout_emit_ends(const LayoutSpec *s, const LayoutInfo *g, u8 *data)
{
    LayoutStatus status;
    if (s->arch == LAYOUT_X86) {
        static const u8 header[] = {
            0xf3,0x0f,0x1e,0xfa, 0x31,0xc0, 0x48,0x85,0xff,
            0x0f,0x85,5,0,0,0, 0xe9,0,0,0,0, 0x31,0xd2, 0xe9,0,0,0,0
        };
        static const u8 tail[] = {
            0x48,0xff,0xc0, 0x48,0xff,0xcf, 0x0f,0x84,5,0,0,0, 0xe9,0,0,0,0, 0xc3
        };
        memcpy(data, header, sizeof header);
        memcpy(data + g->tail, tail, sizeof tail);
        data[g->setup] = 0x85; data[g->setup + 1] = 0xd2; /* test edx,edx */
        status = layout_branch(data, s->arch, 15, g->exit, LAYOUT_JUMP);
        if (status == LAYOUT_OK) status = layout_branch(data, s->arch, 22, g->setup, LAYOUT_JUMP);
        if (status == LAYOUT_OK) status = layout_branch(data, s->arch, g->tail + 12, g->setup, LAYOUT_JUMP);
    } else {
        static const uint32_t header[] = {
            0xd503245fu, 0xaa0003e1u, 0xd2800000u, 0xb5000041u, 0x14000000u, 0x14000000u
        }; /* bti c; mov x1,x0; mov x0,0; cbnz x1,+8; b exit; b setup */
        static const uint32_t tail[] = {
            0x91000400u, 0xf1000421u, 0x54000040u, 0x14000000u, 0xd65f03c0u
        }; /* add x0,1; subs x1,1; b.eq exit; b setup; ret */
        for (size_t i = 0; i < sizeof header / sizeof header[0]; i++) layout_put32(data + 4 * i, header[i]);
        for (size_t i = 0; i < sizeof tail / sizeof tail[0]; i++) layout_put32(data + g->tail + 4 * i, tail[i]);
        layout_put32(data + g->setup, 0xeb1f03ffu); /* cmp xzr,xzr: ready Z=1 */
        status = layout_branch(data, s->arch, 16, g->exit, LAYOUT_JUMP);
        if (status == LAYOUT_OK) status = layout_branch(data, s->arch, 20, g->setup, LAYOUT_JUMP);
        if (status == LAYOUT_OK) status = layout_branch(data, s->arch, g->tail + 12, g->setup, LAYOUT_JUMP);
    }
    return status;
}

/* Emits a layout visiting its sites in `order` (NULL: sequential). */
static LayoutStatus layout_emit(const LayoutSpec *s, const size_t *order,
                                u8 *data, size_t capacity, LayoutInfo *info)
{
    LayoutInfo g;
    LayoutStatus status = layout_geometry(s, &g);
    if (status != LAYOUT_OK) return status;
    if (!data || capacity < g.bytes) return LAYOUT_RANGE;
    status = layout_check_order(s, order);
    if (status != LAYOUT_OK) return status;
    if (s->arch == LAYOUT_X86) memset(data, 0x90, g.bytes);
    else for (size_t i = 0; i < g.bytes; i += 4) layout_put32(data + i, 0xd503201fu);
    status = layout_emit_ends(s, &g, data);
    for (size_t i = 0; i < s->nodes && status == LAYOUT_OK; i++) {
        const size_t at = g.nodes_offset + layout_site(order, i) * s->spacing;
        if (s->kind == LAYOUT_FILL) {
            layout_fill_site(data, s->arch, at);
            continue;
        }
        const size_t target = i + 1 == s->nodes ? g.tail : g.nodes_offset + layout_site(order, i + 1) * s->spacing;
        status = layout_branch(data, s->arch, at, target, s->kind);
    }
    if (status == LAYOUT_OK) *info = g;
    return status;
}

/* Restricted decoder: separate from the encoder, including signed offsets.
 * No arbitrary instruction can reach execution through this validator. */
/* An x86 site's rel32 field and the address it is relative to, or 0 if
 * its opcode is not the kind's. */
static int layout_x86_field(const u8 *data, size_t at, int kind, uint32_t *raw, size_t *origin)
{
    const size_t length = kind == LAYOUT_JUMP ? 5 : 6;
    if (kind == LAYOUT_JUMP && data[at] != 0xe9) return 0;
    if (kind != LAYOUT_JUMP &&
        (data[at] != 0x0f || data[at + 1] != (kind == LAYOUT_TAKEN ? 0x84 : 0x85))) return 0;
    *raw = layout_get32(data + at + length - 4);
    *origin = at + length;
    return 1;
}

/* An A64 B or B.cond's immediate and its width, or 0 if the instruction
 * is not the kind's. */
static int layout_arm_field(uint32_t code, int kind, uint32_t *raw, unsigned *bits)
{
    if (kind == LAYOUT_JUMP) {
        *raw = code & 0x03ffffffu;
        *bits = 26;
        return (code & 0xfc000000u) == 0x14000000u;
    }
    *raw = (code >> 5) & 0x7ffffu;
    *bits = 19;
    return (code & 0xff00001fu) == (kind == LAYOUT_TAKEN ? 0x54000000u : 0x54000001u);
}

static size_t layout_target(const u8 *data, int arch, size_t at, int kind)
{
    uint32_t raw = 0;
    unsigned bits = 32;
    size_t origin = at;
    const int ok = arch == LAYOUT_X86 ? layout_x86_field(data, at, kind, &raw, &origin) :
                   layout_arm_field(layout_get32(data + at), kind, &raw, &bits);
    if (!ok) return SIZE_MAX;
    int64_t signed_value = (int64_t)raw;
    if (raw & ((uint32_t)1 << (bits - 1))) signed_value -= (int64_t)1 << bits;
    const int64_t target = (int64_t)origin + signed_value * (arch == LAYOUT_ARM ? 4 : 1);
    return target < 0 || target > LAYOUT_MAX_BYTES ? SIZE_MAX : (size_t)target;
}

static int layout_padding(const u8 *data, size_t first, size_t end, int arch)
{
    if (arch == LAYOUT_X86) {
        for (size_t i = first; i < end; i++) if (data[i] != 0x90) return 0;
    } else {
        for (size_t i = first; i < end; i += 4) if (layout_get32(data + i) != 0xd503201fu) return 0;
    }
    return 1;
}

/* The fall-through of a fill site, or SIZE_MAX if its bytes differ. */
static size_t layout_fill_target(const u8 *data, int arch, size_t at, size_t spacing)
{
    if (arch == LAYOUT_X86) {
        static const u8 fill[6] = { 0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00 };
        if (memcmp(data + at, fill, sizeof fill)) return SIZE_MAX;
    } else if (layout_get32(data + at) != 0xd503201fu) {
        return SIZE_MAX;
    }
    return at + spacing;
}

static int layout_valid_ends(const LayoutSpec *s, const LayoutInfo *g, const u8 *data)
{
    if (s->arch == LAYOUT_X86) {
        static const u8 first[] = {0xf3,0x0f,0x1e,0xfa,0x31,0xc0,0x48,0x85,0xff};
        static const u8 close[] = {0x48,0xff,0xc0,0x48,0xff,0xcf};
        if (memcmp(data, first, sizeof first) || data[20] != 0x31 || data[21] != 0xd2 ||
            data[g->setup] != 0x85 || data[g->setup + 1] != 0xd2 ||
            memcmp(data + g->tail, close, sizeof close) || data[g->exit] != 0xc3 ||
            layout_target(data, s->arch, 9, LAYOUT_NOT_TAKEN) != 20 ||
            layout_target(data, s->arch, 15, LAYOUT_JUMP) != g->exit ||
            layout_target(data, s->arch, 22, LAYOUT_JUMP) != g->setup ||
            layout_target(data, s->arch, g->tail + 6, LAYOUT_TAKEN) != g->exit ||
            !layout_padding(data, 27, g->setup, s->arch)) return 0;
    } else {
        if (layout_get32(data) != 0xd503245fu || layout_get32(data + 4) != 0xaa0003e1u ||
            layout_get32(data + 8) != 0xd2800000u || layout_get32(data + 12) != 0xb5000041u ||
            layout_get32(data + g->setup) != 0xeb1f03ffu ||
            layout_get32(data + g->tail) != 0x91000400u ||
            layout_get32(data + g->tail + 4) != 0xf1000421u ||
            layout_get32(data + g->exit) != 0xd65f03c0u ||
            layout_target(data, s->arch, 16, LAYOUT_JUMP) != g->exit ||
            layout_target(data, s->arch, 20, LAYOUT_JUMP) != g->setup ||
            layout_target(data, s->arch, g->tail + 8, LAYOUT_TAKEN) != g->exit ||
            !layout_padding(data, 24, g->setup, s->arch)) return 0;
    }
    return layout_target(data, s->arch, g->tail + 12, LAYOUT_JUMP) == g->setup;
}

/* Follows one site of the route from `at`: its next address, or SIZE_MAX
 * if `at` is no unvisited site, the site's bytes or padding differ, or a
 * fall-through kind does not fall through. */
static size_t layout_step(const LayoutSpec *s, const LayoutInfo *g, const u8 *data,
                          u8 *seen, size_t at)
{
    if (at < g->nodes_offset || at >= g->tail || (at - g->nodes_offset) % s->spacing) return SIZE_MAX;
    const size_t node = (at - g->nodes_offset) / s->spacing;
    if (seen[node]) return SIZE_MAX;
    seen[node] = 1;
    const size_t length = layout_site_length(s->arch, s->kind);
    if (!layout_padding(data, at + length, at + s->spacing, s->arch)) return SIZE_MAX;
    if (s->kind == LAYOUT_FILL) return layout_fill_target(data, s->arch, at, s->spacing);
    const size_t target = layout_target(data, s->arch, at, s->kind);
    if (s->kind == LAYOUT_NOT_TAKEN && target != at + s->spacing) return SIZE_MAX;
    return target;
}

static LayoutStatus layout_validate(const LayoutSpec *s, const u8 *data, size_t bytes)
{
    LayoutInfo g;
    LayoutStatus status = layout_geometry(s, &g);
    if (status != LAYOUT_OK) return status;
    if (!data || bytes != g.bytes || !layout_valid_ends(s, &g, data)) return LAYOUT_BYTES;
    u8 *seen = calloc(s->nodes, 1);
    if (!seen) return LAYOUT_MEMORY;
    /* N steps must visit N sites and end at the closure; a failed step,
     * or reaching the closure early, leaves at != g.tail. */
    size_t at = g.nodes_offset;
    for (size_t step = 0; step < s->nodes && at != SIZE_MAX; step++)
        at = layout_step(s, &g, data, seen, at);
    free(seen);
    return at == g.tail ? LAYOUT_OK : LAYOUT_BYTES;
}

/* Site executions (*tested) and generated-code branches per call.  The
 * branch total includes guard, entry routing, loop closure and ret, but
 * excludes the caller's indirect call and timer/perf wrapper; fill sites
 * are no branches. */
static LayoutStatus layout_work(const LayoutSpec *s, u64 traversals, u64 *tested, u64 *branches)
{
    LayoutInfo g;
    LayoutStatus status = layout_geometry(s, &g);
    if (status != LAYOUT_OK) return status;
    if (traversals > (UINT64_MAX - 2) / ((u64)s->nodes + 2)) return LAYOUT_RANGE;
    *tested = (u64)s->nodes * traversals;
    const u64 per = (s->kind == LAYOUT_FILL ? 0 : (u64)s->nodes) + 2;
    *branches = traversals ? per * traversals + 2 : 3;
    return LAYOUT_OK;
}

static int layout_native(int arch)
{
#if LAYOUT_EXEC && defined(__x86_64__)
    return arch == LAYOUT_X86;
#elif LAYOUT_EXEC && defined(__aarch64__)
    return arch == LAYOUT_ARM;
#else
    (void)arch;
    return 0;
#endif
}

static LayoutStatus layout_map(const LayoutSpec *s, const u8 *data, size_t bytes, LayoutMapping *m)
{
    memset(m, 0, sizeof *m);
    LayoutStatus status = layout_validate(s, data, bytes);
    if (status != LAYOUT_OK) return status;
    if (!layout_native(s->arch)) return LAYOUT_UNSUPPORTED;
#if LAYOUT_EXEC
    const long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0 || bytes > SIZE_MAX - ((size_t)page_size - 1) || sizeof m->call != sizeof m->base)
        return LAYOUT_UNSUPPORTED;
    const size_t extent = ((bytes + (size_t)page_size - 1) / (size_t)page_size) * (size_t)page_size;
    void *base = LAYOUT_MMAP(NULL, extent, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) return LAYOUT_MAP_FAILED;
    if (!base) { LAYOUT_MUNMAP(base, extent); return LAYOUT_MAP_FAILED; }
    memcpy(base, data, bytes);
    status = layout_validate(s, base, bytes);
    if (status == LAYOUT_OK) {
        __builtin___clear_cache((char *)base, (char *)base + bytes);
        if (LAYOUT_MPROTECT(base, extent, PROT_READ | PROT_EXEC)) status = LAYOUT_PROTECT_FAILED;
    }
    if (status != LAYOUT_OK) { LAYOUT_MUNMAP(base, extent); return status; }
    m->base = base; m->extent = extent;
    memcpy(&m->call, &base, sizeof m->call);
    return LAYOUT_OK;
#else
    return LAYOUT_UNSUPPORTED;
#endif
}

static void layout_unmap(LayoutMapping *m)
{
#if LAYOUT_EXEC
    if (m->base) LAYOUT_MUNMAP(m->base, m->extent);
#endif
    memset(m, 0, sizeof *m);
}
