/* Acceptance fixture for check_kernels.sh: loop_exit's inner loop has one
 * conditional branch (its back-edge) plus non-branch instructions whose
 * mnemonics start like a branch (AArch64 bic and bfi). The check must not
 * count them: CI requires "ok   Test 6 loop_exit". An AArch64 pattern
 * whose "b." matched any character after the b counted both, and failed
 * this fixture with "found 3". The x86-64 body (bswap) guards acceptance only. */
typedef unsigned long long u64;

__attribute__((noinline))
u64 loop_exit(unsigned c, u64 loops)
{
    u64 acc = 0;
    u64 i;
#if defined(__x86_64__)
    __asm__ __volatile__(
        "test %[l], %[l]\n\t"
        "jz 3f\n"
        "1:\n\t"
        "mov %k[c], %k[i]\n"
        "2:\n\t"
        "inc %[acc]\n\t"
        "bswap %[acc]\n\t"
        "bswap %[acc]\n\t"
        "dec %[i]\n\t"
        "jnz 2b\n\t"
        "dec %[l]\n\t"
        "jnz 1b\n"
        "3:"
        : [acc] "+r"(acc), [i] "=&r"(i), [l] "+r"(loops)
        : [c] "r"(c)
        : "cc");
#elif defined(__aarch64__)
    __asm__ __volatile__(
        "cbz %[l], 3f\n"
        "1:\n\t"
        "mov %w[i], %w[c]\n"
        "2:\n\t"
        "add %[acc], %[acc], #1\n\t"
        "bic %[acc], %[acc], %[l], lsl #63\n\t"
        "bfi %[acc], %[acc], #0, #1\n\t"
        "subs %[i], %[i], #1\n\t"
        "b.ne 2b\n\t"
        "subs %[l], %[l], #1\n\t"
        "b.ne 1b\n"
        "3:"
        : [acc] "+r"(acc), [i] "=&r"(i), [l] "+r"(loops)
        : [c] "r"(c)
        : "cc");
#else
#error "x86-64 and aarch64 only"
#endif
    return acc;
}

int main(void)
{
    return (int)loop_exit(4, 2);
}
