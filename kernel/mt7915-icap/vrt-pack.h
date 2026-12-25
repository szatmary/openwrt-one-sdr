/* SPDX-License-Identifier: ISC
 * Convert native MT7981 sample words into the VITA 49 payload formats: per
 * complex sample I then Q, MSB first, no padding. A native word is
 * little-endian with I in [29:16] and Q in [13:0].
 *
 *   16 bits  each 14-bit value left-justified in 16 (processing-efficient)
 *    8 bits  the top 8 of the 14 bits (processing-efficient)
 *   14 bits  as captured (link-efficient)
 *   10 bits  the top 10 of the 14 bits (link-efficient)
 *
 * Every format is converted eight samples at a time from four registers p0..p3,
 * each holding two samples, s0 low and s1 high.
 *
 *   16 bits  shift and mask both halves, reverse the bytes of each
 *    8 bits  gather each sample's two top bytes into a halfword, then the
 *            halfwords of two registers into one
 *
 * The packed formats work because two samples are a whole number of bytes (7 or
 * 5), so no bit position carries from one pair to the next:
 *
 *   and, and, orr         each half -> one sample with I and Q adjacent
 *   lsr, orr lsl          s0 at the top of the register, s1 right below it
 *   rev, str              8 bytes in wire order; the next pair starts 7 or 5 on
 *
 * Bits below the pair hold leftovers that the next store overwrites.
 *
 *            sample within its half   pair within the register
 *   14 bits  [27:0]                   s0 [63:36], s1 [35:8]
 *   10 bits  [29:10]                  s0 [63:44], s1 [43:24]
 *
 * Integer registers only, scheduled for the in-order Cortex-A53.
 */
#ifndef MT7915_VRT_PACK_H
#define MT7915_VRT_PACK_H

#ifndef __aarch64__
#error "the IQ exporter is AArch64 only"
#endif

/* Bytes the packed formats may write past their 2 * bits * groups of output. */
#define MT7915_IQ_PACK_SLACK 3

/* Apply one instruction to all four pairs, so none waits on its own result. */
#define MT7915_IQ_X4(insn) insn("0") insn("1") insn("2") insn("3")
#define MT7915_IQ_SWAP(n)   "rev	%[t" n "], %[t" n "]\n"

#define MT7915_IQ14_KEEP_I(n) "and	%[t" n "], %[p" n "], #0x3fff00003fff0000\n"
#define MT7915_IQ14_KEEP_Q(n) "and	%[p" n "], %[p" n "], #0x00003fff00003fff\n"
#define MT7915_IQ14_JOIN(n)   "orr	%[p" n "], %[p" n "], %[t" n "], lsr #2\n"
#define MT7915_IQ14_LOW(n)    "lsr	%[t" n "], %[p" n "], #24\n"
#define MT7915_IQ14_HIGH(n)   "orr	%[t" n "], %[t" n "], %[p" n "], lsl #36\n"
#define MT7915_IQ14_STORE						\
	"str	%[t0], [%[dst]]\n"					\
	"stur	%[t1], [%[dst], #7]\n"					\
	"stur	%[t2], [%[dst], #14]\n"					\
	"stur	%[t3], [%[dst], #21]\n"					\
	"add	%[dst], %[dst], #28\n"

#define MT7915_IQ10_KEEP_I(n) "and	%[t" n "], %[p" n "], #0x3ff000003ff00000\n"
#define MT7915_IQ10_KEEP_Q(n) "and	%[p" n "], %[p" n "], #0x00003ff000003ff0\n"
#define MT7915_IQ10_JOIN(n)   "orr	%[p" n "], %[t" n "], %[p" n "], lsl #6\n"
#define MT7915_IQ10_LOW(n)    "lsr	%[t" n "], %[p" n "], #18\n"
#define MT7915_IQ10_HIGH(n)   "orr	%[t" n "], %[t" n "], %[p" n "], lsl #34\n"
#define MT7915_IQ10_STORE						\
	"str	%[t0], [%[dst]]\n"					\
	"stur	%[t1], [%[dst], #5]\n"					\
	"stur	%[t2], [%[dst], #10]\n"					\
	"stur	%[t3], [%[dst], #15]\n"					\
	"add	%[dst], %[dst], #20\n"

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

#define MT7915_IQ16_SHIFT(n) "and	%[p" n "], %[mask16], %[p" n "], lsl #2\n"
#define MT7915_IQ16_SWAP(n)  "rev32	%x[p" n "], %x[p" n "]\n"

/* I is bits [29:22] of a word and Q bits [13:6]: I lands in the low byte. */
#define MT7915_IQ8_I(n)    "and	%[t" n "], %[mask_i], %[p" n "], lsr #22\n"
#define MT7915_IQ8_Q(n)    "and	%[p" n "], %[mask_q], %[p" n "], lsl #2\n"
#define MT7915_IQ8_JOIN(n) "orr	%[t" n "], %[t" n "], %[p" n "]\n"
/* The halfwords of s0 and s1, side by side in the low word. */
#define MT7915_IQ8_PAIR(n) "orr	%[t" n "], %[t" n "], %[t" n "], lsr #16\n"

#define MT7915_IQ16_BODY						\
	MT7915_IQ_X4(MT7915_IQ16_SHIFT)					\
	MT7915_IQ_X4(MT7915_IQ16_SWAP)					\
	"stp	%[p0], %[p1], [%[dst]], #16\n"				\
	"stp	%[p2], %[p3], [%[dst]], #16\n"

#define MT7915_IQ8_BODY							\
	MT7915_IQ_X4(MT7915_IQ8_I)					\
	MT7915_IQ_X4(MT7915_IQ8_Q)					\
	MT7915_IQ_X4(MT7915_IQ8_JOIN)					\
	MT7915_IQ_X4(MT7915_IQ8_PAIR)					\
	"bfi	%[t0], %[t1], #32, #32\n"				\
	"bfi	%[t2], %[t3], #32, #32\n"				\
	"stp	%[t0], %[t2], [%[dst]], #16\n"

#define MT7915_IQ_PACKED_BODY(w)					\
	MT7915_IQ_X4(MT7915_IQ##w##_KEEP_I)				\
	MT7915_IQ_X4(MT7915_IQ##w##_KEEP_Q)				\
	MT7915_IQ_X4(MT7915_IQ##w##_JOIN)				\
	MT7915_IQ_X4(MT7915_IQ##w##_LOW)				\
	MT7915_IQ_X4(MT7915_IQ##w##_HIGH)				\
	MT7915_IQ_X4(MT7915_IQ_SWAP)					\
	MT7915_IQ##w##_STORE

#define MT7915_IQ10_BODY MT7915_IQ_PACKED_BODY(10)
#define MT7915_IQ14_BODY MT7915_IQ_PACKED_BODY(14)

/* `groups` times: load four pairs with `load`, convert and store them. */
#define MT7915_IQ_LOOP(load, body)					\
	asm volatile(							\
		"1:\n"							\
		load							\
		body							\
		"subs	%[groups], %[groups], #1\n"			\
		"b.ne	1b\n"						\
		: [dst] "+r" (dst), [src] "+r" (src),			\
		  [groups] "+r" (groups),				\
		  [p0] "=&r" (p0), [p1] "=&r" (p1),			\
		  [p2] "=&r" (p2), [p3] "=&r" (p3),			\
		  [t0] "=&r" (t0), [t1] "=&r" (t1),			\
		  [t2] "=&r" (t2), [t3] "=&r" (t3)			\
		: [mask16] "r" (0xfffcfffcfffcfffcULL),			\
		  [mask_i] "r" (0x000000ff000000ffULL),			\
		  [mask_q] "r" (0x0000ff000000ff00ULL)			\
		: "cc", "memory")

#define MT7915_IQ_LOOP_STRIDE(body)					\
	do {								\
		if (stride == 4)					\
			MT7915_IQ_LOOP(MT7915_IQ_LOAD_STRIDE4, body);	\
		else							\
			MT7915_IQ_LOOP(MT7915_IQ_LOAD_STRIDE8, body);	\
	} while (0)

/*
 * Convert 8 * groups samples (groups >= 1) found every `stride` bytes (4 or 8)
 * from src, to `bits` (8, 10, 14 or 16) per I and Q. Reads 8 * stride * groups
 * bytes.
 */
static inline void mt7915_iq_pack(unsigned char *dst, const unsigned char *src,
				  unsigned long groups, unsigned int stride,
				  int bits)
{
	unsigned long long p0, p1, p2, p3, t0, t1, t2, t3;

	switch (bits) {
	case 8:
		MT7915_IQ_LOOP_STRIDE(MT7915_IQ8_BODY);
		break;
	case 10:
		MT7915_IQ_LOOP_STRIDE(MT7915_IQ10_BODY);
		break;
	case 14:
		MT7915_IQ_LOOP_STRIDE(MT7915_IQ14_BODY);
		break;
	case 16:
		MT7915_IQ_LOOP_STRIDE(MT7915_IQ16_BODY);
		break;
	}
}

#endif
