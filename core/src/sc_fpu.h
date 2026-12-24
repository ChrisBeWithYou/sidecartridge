/* sidecartridge core: flush-to-zero / denormals-are-zero for the render call.
 * The previous mode is restored on exit so the caller's thread state is unchanged.
 * No system calls: these are plain register reads and writes. */
#ifndef SC_FPU_H
#define SC_FPU_H

#include <stdint.h>

#if defined(__SSE__) || defined(_M_X64) || defined(_M_AMD64) || \
    (defined(_M_IX86_FP) && _M_IX86_FP >= 1) || defined(__x86_64__)
#include <xmmintrin.h>
typedef unsigned int sc_fpu_state;
static inline sc_fpu_state sc_fpu_enter(void)
{
    unsigned int old = _mm_getcsr();
    _mm_setcsr(old | 0x8040u); /* FTZ (bit 15) | DAZ (bit 6) */
    return old;
}
static inline void sc_fpu_leave(sc_fpu_state s) { _mm_setcsr(s); }

#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
typedef uint64_t sc_fpu_state;
static inline sc_fpu_state sc_fpu_enter(void)
{
    uint64_t old;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(old));
    uint64_t neu = old | (1ull << 24); /* FZ */
    __asm__ __volatile__("msr fpcr, %0" : : "r"(neu));
    return old;
}
static inline void sc_fpu_leave(sc_fpu_state s)
{
    __asm__ __volatile__("msr fpcr, %0" : : "r"(s));
}

#elif defined(__arm__) && defined(__ARM_FP) && (defined(__GNUC__) || defined(__clang__))
typedef uint32_t sc_fpu_state;
static inline sc_fpu_state sc_fpu_enter(void)
{
    uint32_t old;
    __asm__ __volatile__("vmrs %0, fpscr" : "=r"(old));
    uint32_t neu = old | (1u << 24); /* FZ */
    __asm__ __volatile__("vmsr fpscr, %0" : : "r"(neu));
    return old;
}
static inline void sc_fpu_leave(sc_fpu_state s)
{
    __asm__ __volatile__("vmsr fpscr, %0" : : "r"(s));
}

#else
typedef int sc_fpu_state;
static inline sc_fpu_state sc_fpu_enter(void) { return 0; }
static inline void sc_fpu_leave(sc_fpu_state s) { (void)s; }
#endif

#endif /* SC_FPU_H */
