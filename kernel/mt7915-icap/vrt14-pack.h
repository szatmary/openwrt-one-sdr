/* SPDX-License-Identifier: ISC
 * Pack native MT7981 sample words into the VITA 49 link-efficient 14-bit
 * profile: per complex sample 28 bits, I then Q, MSB first, no padding.
 *
 * A native word is little-endian with I in [29:16] and Q in [13:0]. Two packed
 * samples are 56 bits, exactly 7 bytes, so no bit position carries from one
 * pair to the next. With the pair in one register, s0 low and s1 high:
 *
 *   and, and, orr lsr #2   each half -> 28-bit sample I:Q in its bits [27:0]
 *   lsr #24, orr lsl #36   s0 in [63:36], s1 in [35:8]
 *   rev, str               8 bytes in wire order; the next pair starts 7 on
 *
 * Bits below [8] hold leftovers that the next store overwrites.
 *
 * Integer registers only, scheduled for the in-order Cortex-A53. NEON needs
 * fewer instructions but about twice the cycles there.
 */
#ifndef MT7915_VRT14_PACK_H
#define MT7915_VRT14_PACK_H

#ifndef __aarch64__
#error "the packed 14-bit exporter is AArch64 only"
#endif

/* Bytes the packer may write past its 28 * groups of output. */
#define MT7915_IQ_PACK14_SLACK 1

/* Apply one instruction to all four pairs, so none waits on its own result. */
#define MT7915_IQ_X4(insn) insn("0") insn("1") insn("2") insn("3")
#define MT7915_IQ_KEEP_I(n) "and	%[t" n "], %[p" n "], #0x3fff00003fff0000\n"
#define MT7915_IQ_KEEP_Q(n) "and	%[p" n "], %[p" n "], #0x00003fff00003fff\n"
#define MT7915_IQ_JOIN(n)   "orr	%[p" n "], %[p" n "], %[t" n "], lsr #2\n"
#define MT7915_IQ_LOW(n)    "lsr	%[t" n "], %[p" n "], #24\n"
#define MT7915_IQ_HIGH(n)   "orr	%[t" n "], %[t" n "], %[p" n "], lsl #36\n"
#define MT7915_IQ_SWAP(n)   "rev	%[t" n "], %[t" n "]\n"

/* Load four pairs into p0..p3 with `load`, then store their 28 bytes. */
#define MT7915_IQ_PACK14_LOOP(load)					\
	asm volatile(							\
		"1:\n"							\
		load							\
		MT7915_IQ_X4(MT7915_IQ_KEEP_I)				\
		MT7915_IQ_X4(MT7915_IQ_KEEP_Q)				\
		MT7915_IQ_X4(MT7915_IQ_JOIN)				\
		MT7915_IQ_X4(MT7915_IQ_LOW)				\
		MT7915_IQ_X4(MT7915_IQ_HIGH)				\
		MT7915_IQ_X4(MT7915_IQ_SWAP)				\
		"str	%[t0], [%[dst]]\n"				\
		"stur	%[t1], [%[dst], #7]\n"				\
		"stur	%[t2], [%[dst], #14]\n"				\
		"stur	%[t3], [%[dst], #21]\n"				\
		"add	%[dst], %[dst], #28\n"				\
		"subs	%[groups], %[groups], #1\n"			\
		"b.ne	1b\n"						\
		: [dst] "+r" (dst), [src] "+r" (src),			\
		  [groups] "+r" (groups),				\
		  [p0] "=&r" (p0), [p1] "=&r" (p1),			\
		  [p2] "=&r" (p2), [p3] "=&r" (p3),			\
		  [t0] "=&r" (t0), [t1] "=&r" (t1),			\
		  [t2] "=&r" (t2), [t3] "=&r" (t3)			\
		: : "cc", "memory")

/* Adjacent words are a pair as they stand. */
#define MT7915_IQ_LOAD_STRIDE4						\
	"ldp	%[p0], %[p1], [%[src]]\n"				\
	"ldp	%[p2], %[p3], [%[src], #16]\n"				\
	"add	%[src], %[src], #32\n"

/* Alternate words: put the next wanted word in the high half. All loads come
 * before the inserts so that no insert stalls on its own load. */
#define MT7915_IQ_LOAD_STRIDE8						\
	"ldp	%[p0], %[t0], [%[src]]\n"				\
	"ldp	%[p1], %[t1], [%[src], #16]\n"				\
	"ldp	%[p2], %[t2], [%[src], #32]\n"				\
	"ldp	%[p3], %[t3], [%[src], #48]\n"				\
	"add	%[src], %[src], #64\n"					\
	MT7915_IQ_X4(MT7915_IQ_INSERT)
#define MT7915_IQ_INSERT(n) "bfi	%[p" n "], %[t" n "], #32, #32\n"

/*
 * Pack 8 * groups samples (groups >= 1) found every `stride` bytes (4 or 8)
 * from src. Reads 8 * stride * groups bytes.
 */
static inline void mt7915_iq_pack14(unsigned char *dst,
				    const unsigned char *src,
				    unsigned long groups, unsigned int stride)
{
	unsigned long long p0, p1, p2, p3, t0, t1, t2, t3;

	if (stride == 4)
		MT7915_IQ_PACK14_LOOP(MT7915_IQ_LOAD_STRIDE4);
	else
		MT7915_IQ_PACK14_LOOP(MT7915_IQ_LOAD_STRIDE8);
}

#endif
