/* SPDX-License-Identifier: MIT
 * Round-trips the packed (link-efficient) VITA profiles through the shared
 * parser: a context packet selects the width, a data packet carries known
 * signed I/Q, and vrt_sample must return every value in the 14-bit scale: at
 * the middle of the range of native values that the wire value stands for.
 */
#include "vrt-parse.h"
#include <stdio.h>
#include <string.h>

static void wr32(uint8_t *p, uint32_t v) {
    p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v;
}
/* MSB-first writer, the inverse of vrt_get. */
static void put_bits(uint8_t *buf, size_t bitpos, int val, unsigned width) {
    unsigned v = (unsigned)val & ((1u << width) - 1u);
    for (unsigned b = width; b--; bitpos++)
        if ((v >> b) & 1u) buf[bitpos>>3] |= (uint8_t)(0x80u >> (bitpos & 7u));
}

static int round_trip(unsigned width) {
    const int hi = (1 << (width - 1)) - 1, lo = -hi - 1;
    const int iq[][2] = {
        {0,0}, {1,-1}, {hi,lo}, {lo,hi}, {hi/3,-hi/5}, {-1,1}, {hi/2,lo/2}, {13,-14},
        {7,-7}, {127,-128}, {hi-1,lo+1}, {hi/7,-hi/11}, {-2,2}, {100,-200}, {-300,300}, {lo,0},
    };
    const int n = (int)(sizeof(iq)/sizeof(iq[0]));

    uint8_t ctx[36] = {0};
    wr32(ctx, (4u<<28) | 9u);              /* type 4, 9 words */
    wr32(ctx+4, 0x0A0B0C0D);               /* stream id */
    wr32(ctx+8, (1u<<27)|(1u<<21)|(1u<<15));
    uint64_t freq = (uint64_t)2437000000ull << 20, rate = (uint64_t)40000000ull << 20;
    wr32(ctx+12, (uint32_t)(freq>>32)); wr32(ctx+16, (uint32_t)freq);
    wr32(ctx+20, (uint32_t)(rate>>32)); wr32(ctx+24, (uint32_t)rate);
    wr32(ctx+28, (1u<<31)|(1u<<29)|((width-1)<<6)|(width-1));

    size_t payload = (size_t)n * 2 * width / 8, words = (8 + payload) / 4;
    uint8_t data[128] = {0};
    wr32(data, (1u<<28) | (uint32_t)words);
    wr32(data+4, 0x0A0B0C0D);
    for (int k = 0; k < n; k++) {
        put_bits(data+8, (size_t)k*2*width, iq[k][0], width);
        put_bits(data+8, (size_t)k*2*width + width, iq[k][1], width);
    }

    struct vrt_state st = {0};
    struct vrt_packet pk;
    if (vrt_parse(ctx, 36, &st, &pk) != 1) { puts("FAIL: context rejected"); return 1; }
    if (!st.packed || st.bits != width) { puts("FAIL: packed/bits not set"); return 1; }
    if (vrt_parse(data, words*4, &st, &pk) != 2) { puts("FAIL: data rejected"); return 1; }
    if ((int)pk.count != n) { printf("FAIL: count %zu != %d\n", pk.count, n); return 1; }
    for (int k = 0; k < n; k++) {
        int i, q, scale = 1 << (14 - width), mid = scale / 2;
        vrt_sample(&st, pk.samples, (size_t)k, &i, &q);
        const int wi = iq[k][0]*scale + mid, wq = iq[k][1]*scale + mid;
        if (i != wi || q != wq) {
            printf("FAIL: width %u sample %d got (%d,%d) want (%d,%d)\n",
                   width, k, i, q, wi, wq);
            return 1;
        }
    }
    /* Ten samples padded to 32 bits are outside this profile, which has whole
     * groups of eight only. Rejection must not advance the counter. */
    unsigned next = st.next_count, bytes = 8 + (10*2*width + 31) / 32 * 4;
    wr32(data, (1u<<28) | bytes/4);
    if (vrt_parse(data, bytes, &st, &pk) != 0 || st.next_count != next) {
        puts("FAIL: padded packet accepted"); return 1;
    }
    printf("PASS: packed %u-bit context + data round-trip\n", width);
    return 0;
}

int main(void) { return round_trip(10) | round_trip(14); }
