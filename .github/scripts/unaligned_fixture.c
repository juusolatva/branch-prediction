/* Regression fixture for check_kernels.sh: count_decisions is the
 * benchmark's asm kernel without its .p2align 6, in a function aligned to
 * 64 bytes, so its inner loop starts after the guards, off the boundary.
 * Its data branch is intact.  CI requires
 * "FAIL Test 2 count_decisions: inner loop at offset N of its 64-byte line, expected 0". */
#include <stddef.h>

typedef unsigned long long u64;
typedef unsigned char      u8;

__attribute__((noinline, aligned(64)))
u64 count_decisions(const u8 *decisions, size_t n, unsigned n_reps)
{
    u64 acc = 0;
    const u8 *p;
    unsigned r = n_reps;
#if defined(__x86_64__)
    __asm__ __volatile__(
        "test %[n], %[n]\n\t"
        "jz 4f\n\t"
        "test %k[r], %k[r]\n\t"
        "jz 4f\n"
        "1:\n\t"
        "mov %[arr], %[p]\n"
        "2:\n\t"
        "cmpb $0, (%[p])\n\t"
        "je 3f\n\t"
        "inc %[acc]\n"
        "3:\n\t"
        "inc %[p]\n\t"
        "cmp %[end], %[p]\n\t"
        "jne 2b\n\t"
        "dec %k[r]\n\t"
        "jnz 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [r] "+r"(r)
        : [arr] "r"(decisions), [end] "r"(decisions + n), [n] "r"(n)
        : "cc", "memory");
#elif defined(__aarch64__)
    u64 v;
    __asm__ __volatile__(
        "cbz %[n], 4f\n\t"
        "cbz %w[r], 4f\n"
        "1:\n\t"
        "mov %[p], %[arr]\n"
        "2:\n\t"
        "ldrb %w[v], [%[p]], #1\n\t"
        "cbz %w[v], 3f\n\t"
        "add %[acc], %[acc], #1\n"
        "3:\n\t"
        "cmp %[p], %[end]\n\t"
        "b.ne 2b\n\t"
        "subs %w[r], %w[r], #1\n\t"
        "b.ne 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [v] "=&r"(v), [r] "+r"(r)
        : [arr] "r"(decisions), [end] "r"(decisions + n), [n] "r"(n)
        : "cc", "memory");
#else
#  error "x86-64 and aarch64 only"
#endif
    return acc;
}

int main(void)
{
    static const u8 d[4] = { 1, 0, 1, 1 };
    return count_decisions(d, sizeof d, 1) == 3 ? 0 : 1;
}
