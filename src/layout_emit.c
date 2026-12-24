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
/* Where a layout is emitted. */
typedef struct {
    u8    *data;
    size_t capacity;
} LayoutBuffer;
/* One branch instruction: its kind, address and target (offsets). */
typedef struct {
    int    kind;
    size_t at;
    size_t target;
} LayoutBranch;
/* What differs between the architectures' layouts: the bytes of the flag
 * setup, closure and return, and the unit every address is a multiple of. */
typedef struct {
    size_t setup;
    size_t tail;
    size_t ret;
    size_t unit;
} LayoutArch;

static const char *layout_status(LayoutStatus status)
{
    static const char *const names[] = {
        "ok", "invalid-config", "invalid-order", "displacement-range", "invalid-bytes",
        "allocation-failed", "unsupported-backend", "mapping-failed", "protection-failed"
    };
    return names[status];
}

/* The architecture's constants, or NULL if there is no emitter for it. */
static const LayoutArch *layout_arch(int arch)
{
    static const LayoutArch x86 = { 2, 18, 1, 1 };
    static const LayoutArch arm = { 4, 20, 4, 4 };
    if (arch == LAYOUT_X86) return &x86;
    return arch == LAYOUT_ARM ? &arm : NULL;
}

static int layout_within(size_t v, size_t lo, size_t hi)
{
    return v >= lo && v <= hi;
}

static int layout_spec_ok(const LayoutSpec *s, size_t unit)
{
    if (s->kind < LAYOUT_JUMP || s->kind > LAYOUT_FILL) return 0;
    if (!layout_within(s->nodes, 1, LAYOUT_MAX_NODES)) return 0;
    if (!layout_within(s->spacing, 8, 64)) return 0;
    if (!layout_within(s->placement, 0, 63)) return 0;
    return s->spacing % unit == 0 && s->placement % unit == 0;
}

static LayoutStatus layout_geometry(const LayoutSpec *s, LayoutInfo *g)
{
    const LayoutArch *a = layout_arch(s->arch);
    if (!a || !layout_spec_ok(s, a->unit)) return LAYOUT_CONFIG;
    g->nodes_offset = 64 + s->placement;
    g->setup = g->nodes_offset - a->setup;
    if (s->nodes > (SIZE_MAX - g->nodes_offset - a->tail) / s->spacing)
        return LAYOUT_RANGE;
    g->tail = g->nodes_offset + s->nodes * s->spacing;
    g->bytes = g->tail + a->tail;
    g->exit = g->bytes - a->ret;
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

/* Bytes of one site's instruction. */
static size_t layout_site_length(int arch, int kind)
{
    if (arch == LAYOUT_ARM) return 4;
    return kind == LAYOUT_JUMP ? 5 : 6;
}

static LayoutStatus layout_branch_x86(u8 *data, LayoutBranch b)
{
    const size_t end = b.at + layout_site_length(LAYOUT_X86, b.kind);
    const int64_t delta = (int64_t)b.target - (int64_t)end;
    if (delta < INT32_MIN || delta > INT32_MAX) return LAYOUT_RANGE;
    if (b.kind == LAYOUT_JUMP) {
        data[b.at] = 0xe9;
    } else {
        data[b.at] = 0x0f;
        data[b.at + 1] = b.kind == LAYOUT_TAKEN ? 0x84 : 0x85;
    }
    layout_put32(data + end - 4, (uint32_t)delta);
    return LAYOUT_OK;
}

static LayoutStatus layout_branch_arm(u8 *data, LayoutBranch b)
{
    const int64_t delta = (int64_t)b.target - (int64_t)b.at;
    const unsigned bits = b.kind == LAYOUT_JUMP ? 26 : 19;
    const int64_t limit = (int64_t)1 << (bits - 1);   /* in instructions */
    if (delta % 4) return LAYOUT_RANGE;
    if (delta / 4 < -limit || delta / 4 >= limit) return LAYOUT_RANGE;
    const uint32_t imm = (uint32_t)(delta / 4) & (((uint32_t)1 << bits) - 1);
    const uint32_t cond = b.kind == LAYOUT_TAKEN ? 0 : 1;   /* B.EQ or B.NE */
    layout_put32(data + b.at, b.kind == LAYOUT_JUMP ? 0x14000000u | imm
                                                    : 0x54000000u | (imm << 5) | cond);
    return LAYOUT_OK;
}

static LayoutStatus layout_branch(u8 *data, int arch, LayoutBranch b)
{
    if (b.at > LAYOUT_MAX_BYTES || b.target > LAYOUT_MAX_BYTES) return LAYOUT_RANGE;
    return arch == LAYOUT_X86 ? layout_branch_x86(data, b) : layout_branch_arm(data, b);
}

/* A fill site: the not-taken site's length without a branch (x86 nopw
 * 0x0(%rax,%rax,1), six bytes; A64 nop). */
static const u8 layout_x86_fill[6] = { 0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00 };

static void layout_fill_site(u8 *data, int arch, size_t at)
{
    if (arch == LAYOUT_X86) memcpy(data + at, layout_x86_fill, sizeof layout_x86_fill);
    else layout_put32(data + at, 0xd503201fu);
}

/* Site visited i-th: order[i], or i for sequential order (NULL). */
static size_t layout_site(const size_t *order, size_t i)
{
    return order ? order[i] : i;
}

/* Marks the i-th site of a route as seen; 0 if it is no site, was seen
 * before, or is out of sequence for a kind that falls through. */
static int layout_order_step(const LayoutSpec *s, const size_t *order, size_t i, u8 *seen)
{
    const size_t site = order[i];
    const int falls_through = s->kind == LAYOUT_NOT_TAKEN || s->kind == LAYOUT_FILL;
    if (site >= s->nodes || seen[site]) return 0;
    seen[site] = 1;
    return !falls_through || site == i;
}

static LayoutStatus layout_check_order(const LayoutSpec *s, const size_t *order)
{
    if (!order) return LAYOUT_OK;   /* sequential: valid for every kind */
    if (order[0] != 0) return LAYOUT_ORDER;
    u8 *seen = calloc(s->nodes, 1);
    if (!seen) return LAYOUT_MEMORY;
    size_t i = 0;
    while (i < s->nodes && layout_order_step(s, order, i, seen)) i++;
    free(seen);
    return i == s->nodes ? LAYOUT_OK : LAYOUT_ORDER;
}

/* Everything outside the sites and the padding, but for the jumps'
 * displacements (layout_emit_ends()). */
static void layout_x86_ends(const LayoutInfo *g, u8 *data)
{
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
}

/* Writes n A64 instructions from `at` on. */
static void layout_put_words(u8 *at, const uint32_t *words, size_t n)
{
    for (size_t i = 0; i < n; i++) layout_put32(at + 4 * i, words[i]);
}

static void layout_arm_ends(const LayoutInfo *g, u8 *data)
{
    static const uint32_t header[] = {
        0xd503245fu, 0xaa0003e1u, 0xd2800000u, 0xb5000041u, 0x14000000u, 0x14000000u
    }; /* bti c; mov x1,x0; mov x0,0; cbnz x1,+8; b exit; b setup */
    static const uint32_t tail[] = {
        0x91000400u, 0xf1000421u, 0x54000040u, 0x14000000u, 0xd65f03c0u
    }; /* add x0,1; subs x1,1; b.eq exit; b setup; ret */
    layout_put_words(data, header, sizeof header / sizeof header[0]);
    layout_put_words(data + g->tail, tail, sizeof tail / sizeof tail[0]);
    layout_put32(data + g->setup, 0xeb1f03ffu); /* cmp xzr,xzr: ready Z=1 */
}

/* Emits n branches; the first failure's status. */
static LayoutStatus layout_put_branches(u8 *data, int arch, const LayoutBranch *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const LayoutStatus status = layout_branch(data, arch, b[i]);
        if (status != LAYOUT_OK) return status;
    }
    return LAYOUT_OK;
}

static LayoutStatus layout_emit_ends(const LayoutSpec *s, const LayoutInfo *g, u8 *data)
{
    const int x86 = s->arch == LAYOUT_X86;
    if (x86) layout_x86_ends(g, data);
    else     layout_arm_ends(g, data);
    /* No traversals: return; else enter the loop; back edge. */
    const LayoutBranch jumps[] = {
        { LAYOUT_JUMP, x86 ? 15 : 16, g->exit },
        { LAYOUT_JUMP, x86 ? 22 : 20, g->setup },
        { LAYOUT_JUMP, g->tail + 12, g->setup },
    };
    return layout_put_branches(data, s->arch, jumps, sizeof jumps / sizeof jumps[0]);
}

static void layout_fill_nops(u8 *data, int arch, size_t bytes)
{
    if (arch == LAYOUT_X86) {
        memset(data, 0x90, bytes);
        return;
    }
    for (size_t i = 0; i < bytes; i += 4) layout_put32(data + i, 0xd503201fu);
}

/* Emits every site, each branching to the next in `order`, the last to the
 * closure. */
static LayoutStatus layout_emit_sites(const LayoutSpec *s, const LayoutInfo *g,
                                      const size_t *order, u8 *data)
{
    LayoutStatus status = LAYOUT_OK;
    for (size_t i = 0; i < s->nodes && status == LAYOUT_OK; i++) {
        const size_t at = g->nodes_offset + layout_site(order, i) * s->spacing;
        if (s->kind == LAYOUT_FILL) {
            layout_fill_site(data, s->arch, at);
            continue;
        }
        size_t next = g->tail;
        if (i + 1 < s->nodes) next = g->nodes_offset + layout_site(order, i + 1) * s->spacing;
        status = layout_branch(data, s->arch, (LayoutBranch){ s->kind, at, next });
    }
    return status;
}

/* Emits a layout visiting its sites in `order` (NULL: sequential). */
static LayoutStatus layout_emit(const LayoutSpec *s, const size_t *order,
                                LayoutBuffer out, LayoutInfo *info)
{
    LayoutInfo g;
    LayoutStatus status = layout_geometry(s, &g);
    if (status != LAYOUT_OK) return status;
    if (!out.data || out.capacity < g.bytes) return LAYOUT_RANGE;
    status = layout_check_order(s, order);
    if (status != LAYOUT_OK) return status;
    layout_fill_nops(out.data, s->arch, g.bytes);
    status = layout_emit_ends(s, &g, out.data);
    if (status == LAYOUT_OK) status = layout_emit_sites(s, &g, order, out.data);
    if (status == LAYOUT_OK) *info = g;
    return status;
}

/* Restricted decoder: separate from the encoder, including signed offsets.
 * No arbitrary instruction can reach execution through this validator. */
/* A decoded branch displacement: its raw field and width, the address it is
 * relative to and the bytes it counts. */
typedef struct {
    uint32_t raw;
    unsigned bits;
    size_t   origin;
    int      scale;
} LayoutField;

static int layout_x86_opcode_ok(const u8 *code, int kind)
{
    if (kind == LAYOUT_JUMP) return code[0] == 0xe9;
    return code[0] == 0x0f && code[1] == (kind == LAYOUT_TAKEN ? 0x84 : 0x85);
}

/* An x86 site's rel32 field, or 0 if its opcode is not the kind's. */
static int layout_x86_field(const u8 *data, size_t at, int kind, LayoutField *f)
{
    if (!layout_x86_opcode_ok(data + at, kind)) return 0;
    f->origin = at + (kind == LAYOUT_JUMP ? 5 : 6);
    f->raw = layout_get32(data + f->origin - 4);
    f->bits = 32;
    f->scale = 1;
    return 1;
}

/* An A64 B or B.cond's immediate, or 0 if the instruction is not the
 * kind's. */
static int layout_arm_field(const u8 *data, size_t at, int kind, LayoutField *f)
{
    const uint32_t code = layout_get32(data + at);
    f->origin = at;
    f->scale = 4;
    if (kind == LAYOUT_JUMP) {
        f->raw = code & 0x03ffffffu;
        f->bits = 26;
        return (code & 0xfc000000u) == 0x14000000u;
    }
    f->raw = (code >> 5) & 0x7ffffu;
    f->bits = 19;
    return (code & 0xff00001fu) == (kind == LAYOUT_TAKEN ? 0x54000000u : 0x54000001u);
}

static size_t layout_target(const u8 *data, int arch, size_t at, int kind)
{
    LayoutField f;
    const int ok = arch == LAYOUT_X86 ? layout_x86_field(data, at, kind, &f)
                                      : layout_arm_field(data, at, kind, &f);
    if (!ok) return SIZE_MAX;
    int64_t signed_value = (int64_t)f.raw;
    if (f.raw & ((uint32_t)1 << (f.bits - 1))) signed_value -= (int64_t)1 << f.bits;
    const int64_t target = (int64_t)f.origin + signed_value * f.scale;
    return target < 0 || target > LAYOUT_MAX_BYTES ? SIZE_MAX : (size_t)target;
}

/* 1 if [first, end) holds only one-instruction nops. */
static int layout_padding(const u8 *data, size_t first, size_t end, int arch)
{
    const size_t unit = arch == LAYOUT_X86 ? 1 : 4;
    size_t i = first;
    while (i < end && (unit == 1 ? data[i] == 0x90 : layout_get32(data + i) == 0xd503201fu)) i += unit;
    return i >= end;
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

/* 1 if every one of n branches decodes to its kind and target. */
static int layout_targets_ok(const u8 *data, int arch, const LayoutBranch *b, size_t n)
{
    size_t i = 0;
    while (i < n && layout_target(data, arch, b[i].at, b[i].kind) == b[i].target) i++;
    return i == n;
}

/* The header, flag setup, closure and return outside the branches. */
static int layout_x86_ends_ok(const LayoutInfo *g, const u8 *data)
{
    static const u8 first[] = {0xf3,0x0f,0x1e,0xfa,0x31,0xc0,0x48,0x85,0xff};
    static const u8 entry[] = {0x31,0xd2};
    static const u8 setup[] = {0x85,0xd2};
    static const u8 close[] = {0x48,0xff,0xc0,0x48,0xff,0xcf};
    static const u8 ret[] = {0xc3};
    const struct { size_t at; const u8 *bytes; size_t n; } parts[] = {
        { 0, first, sizeof first }, { 20, entry, sizeof entry }, { g->setup, setup, sizeof setup },
        { g->tail, close, sizeof close }, { g->exit, ret, sizeof ret },
    };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++)
        if (memcmp(data + parts[i].at, parts[i].bytes, parts[i].n)) return 0;
    return 1;
}

static int layout_arm_ends_ok(const LayoutInfo *g, const u8 *data)
{
    const struct { size_t at; uint32_t code; } parts[] = {
        { 0, 0xd503245fu }, { 4, 0xaa0003e1u }, { 8, 0xd2800000u }, { 12, 0xb5000041u },
        { g->setup, 0xeb1f03ffu }, { g->tail, 0x91000400u }, { g->tail + 4, 0xf1000421u },
        { g->exit, 0xd65f03c0u },
    };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++)
        if (layout_get32(data + parts[i].at) != parts[i].code) return 0;
    return 1;
}

static int layout_valid_ends(const LayoutSpec *s, const LayoutInfo *g, const u8 *data)
{
    const LayoutBranch x86[] = {
        { LAYOUT_NOT_TAKEN, 9, 20 }, { LAYOUT_JUMP, 15, g->exit }, { LAYOUT_JUMP, 22, g->setup },
        { LAYOUT_TAKEN, g->tail + 6, g->exit }, { LAYOUT_JUMP, g->tail + 12, g->setup },
    };
    const LayoutBranch arm[] = {   /* the guard, cbnz, is checked as a word */
        { LAYOUT_JUMP, 16, g->exit }, { LAYOUT_JUMP, 20, g->setup },
        { LAYOUT_TAKEN, g->tail + 8, g->exit }, { LAYOUT_JUMP, g->tail + 12, g->setup },
    };
    if (s->arch == LAYOUT_X86)
        return layout_x86_ends_ok(g, data) &&
               layout_targets_ok(data, s->arch, x86, sizeof x86 / sizeof x86[0]) &&
               layout_padding(data, 27, g->setup, s->arch);
    return layout_arm_ends_ok(g, data) &&
           layout_targets_ok(data, s->arch, arm, sizeof arm / sizeof arm[0]) &&
           layout_padding(data, 24, g->setup, s->arch);
}

/* A layout whose route is being followed, with the sites seen so far. */
typedef struct {
    const LayoutSpec *s;
    const LayoutInfo *g;
    const u8         *data;
    u8               *seen;
} LayoutWalk;

/* The number of the site at address `at`, or SIZE_MAX if none starts there. */
static size_t layout_site_at(const LayoutWalk *w, size_t at)
{
    if (at < w->g->nodes_offset || at >= w->g->tail) return SIZE_MAX;
    const size_t offset = at - w->g->nodes_offset;
    return offset % w->s->spacing ? SIZE_MAX : offset / w->s->spacing;
}

/* Follows one site of the route from `at`: its next address, or SIZE_MAX
 * if `at` is no unvisited site, the site's bytes or padding differ, or a
 * fall-through kind does not fall through. */
static size_t layout_step(const LayoutWalk *w, size_t at)
{
    const LayoutSpec *s = w->s;
    const size_t node = layout_site_at(w, at);
    if (node == SIZE_MAX || w->seen[node]) return SIZE_MAX;
    w->seen[node] = 1;
    const size_t next = at + s->spacing;
    if (!layout_padding(w->data, at + layout_site_length(s->arch, s->kind), next, s->arch))
        return SIZE_MAX;
    if (s->kind == LAYOUT_FILL) return layout_fill_target(w->data, s->arch, at, s->spacing);
    const size_t target = layout_target(w->data, s->arch, at, s->kind);
    if (s->kind == LAYOUT_NOT_TAKEN && target != next) return SIZE_MAX;
    return target;
}

/* Follows the route: N steps must visit N sites and end at the closure; a
 * failed step, or reaching the closure early, ends elsewhere. */
static LayoutStatus layout_check_route(const LayoutSpec *s, const LayoutInfo *g, const u8 *data)
{
    u8 *seen = calloc(s->nodes, 1);
    if (!seen) return LAYOUT_MEMORY;
    const LayoutWalk walk = { s, g, data, seen };
    size_t at = g->nodes_offset;
    for (size_t step = 0; step < s->nodes && at != SIZE_MAX; step++)
        at = layout_step(&walk, at);
    free(seen);
    return at == g->tail ? LAYOUT_OK : LAYOUT_BYTES;
}

static LayoutStatus layout_validate(const LayoutSpec *s, const u8 *data, size_t bytes)
{
    LayoutInfo g;
    const LayoutStatus status = layout_geometry(s, &g);
    if (status != LAYOUT_OK) return status;
    if (!data || bytes != g.bytes) return LAYOUT_BYTES;
    if (!layout_valid_ends(s, &g, data)) return LAYOUT_BYTES;
    return layout_check_route(s, &g, data);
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

static void layout_unmap(LayoutMapping *m)
{
#if LAYOUT_EXEC
    if (m->base) LAYOUT_MUNMAP(m->base, m->extent);
#endif
    memset(m, 0, sizeof *m);
}

#if LAYOUT_EXEC
/* bytes rounded up to whole pages, or 0 if that is unknown or overflows. */
static size_t layout_extent(size_t bytes)
{
    const long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) return 0;
    const size_t page = (size_t)page_size;
    if (bytes > SIZE_MAX - (page - 1)) return 0;
    return (bytes + page - 1) / page * page;
}

/* A new writable mapping, or NULL. */
static void *layout_new_mapping(size_t extent)
{
    void *base = LAYOUT_MMAP(NULL, extent, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) return NULL;
    if (!base) LAYOUT_MUNMAP(base, extent);   /* a LayoutMapping at NULL means none */
    return base;
}

/* Copies a layout into its writable mapping, validates the copy and makes
 * it executable. */
static LayoutStatus layout_load(const LayoutSpec *s, const u8 *data, size_t bytes,
                                const LayoutMapping *m)
{
    memcpy(m->base, data, bytes);
    const LayoutStatus status = layout_validate(s, m->base, bytes);
    if (status != LAYOUT_OK) return status;
    __builtin___clear_cache((char *)m->base, (char *)m->base + bytes);
    if (LAYOUT_MPROTECT(m->base, m->extent, PROT_READ | PROT_EXEC)) return LAYOUT_PROTECT_FAILED;
    return LAYOUT_OK;
}
#endif

static LayoutStatus layout_map(const LayoutSpec *s, const u8 *data, size_t bytes, LayoutMapping *m)
{
    memset(m, 0, sizeof *m);
    LayoutStatus status = layout_validate(s, data, bytes);
    if (status != LAYOUT_OK) return status;
    if (!layout_native(s->arch)) return LAYOUT_UNSUPPORTED;
#if LAYOUT_EXEC
    const size_t extent = layout_extent(bytes);
    if (!extent || sizeof m->call != sizeof m->base) return LAYOUT_UNSUPPORTED;
    void *base = layout_new_mapping(extent);
    if (!base) return LAYOUT_MAP_FAILED;
    m->base = base;
    m->extent = extent;
    status = layout_load(s, data, bytes, m);
    if (status == LAYOUT_OK) memcpy(&m->call, &base, sizeof m->call);
    else                     layout_unmap(m);
    return status;
#else
    return LAYOUT_UNSUPPORTED;
#endif
}
