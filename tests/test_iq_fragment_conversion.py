#!/usr/bin/env python3
"""Exercise the actual driver conversion helpers: every wire format, both native
strides, arbitrary skb boundaries, and the format word the host parser reads.

The conversion is AArch64 assembly, so this needs an AArch64 compiler and
machine. Elsewhere: CC="aarch64-linux-gnu-gcc -static" with qemu-user binfmt.
"""
from pathlib import Path
import os, shlex, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'kernel/mt7915-icap/udp-export.inc').read_text()
s=s[s.index('static u32 mt7915_iq_format_word'):s.index('static int mt7915_iq_worker')]
# The helpers under test, without the context sender that sits between them.
s=(s[:s.index('/* VITA 49 IF-Context')] + s[s.index('/* Convert `count` samples'):])
prefix=r'''
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include "vrt-parse.h"
#include "vrt-pack.h"
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
#define min(a,b) ((a)<(b)?(a):(b))
struct sk_buff { u8 data[8240]; };
struct skb_seq_state { struct sk_buff *skb; unsigned split; };
static unsigned skb_seq_read(unsigned off, const u8 **p, struct skb_seq_state *st) {
    *p=st->skb->data+44+off;
    return min(8192-off, st->split-off%st->split);
}
static int skb_copy_bits(struct sk_buff *s,unsigned off,void *p,unsigned n) {
    if(off+n>sizeof(s->data)) return -1;
    memcpy(p,s->data+off,n); return 0;
}
static u32 get_unaligned_le32(const void *p) { u32 n;memcpy(&n,p,4);return n; }
static void put_unaligned_be32(u32 v,void *p) {v=__builtin_bswap32(v);memcpy(p,&v,4);}
static void put_unaligned_be64(u64 v,void *p) {v=__builtin_bswap64(v);memcpy(p,&v,8);}
'''
suffix=r'''
/* Independent bit-at-a-time reference for the packed profiles: MSB first. */
static void put_bits(u8 *buf, size_t bitpos, u32 v, int width) {
 for(int b=width-1;b>=0;b--,bitpos++) if((v>>b)&1) buf[bitpos>>3]|=0x80>>(bitpos&7);
}
static const int formats[]={8,10,14,16};
static unsigned packet_samples(int bits) { return bits==16?360u:bits==14?416u:bits==10?584u:720u; }

/* The context's format word must be accepted by the host parser as this format. */
static int check_format_word(int bits) {
 u8 ctx[36]={0}; struct vrt_state st={0}; struct vrt_packet pkt;
 put_unaligned_be32((4u<<28)|9,ctx); put_unaligned_be32(1,ctx+4);
 put_unaligned_be32((1u<<27)|(1u<<21)|(1u<<15),ctx+8);
 put_unaligned_be64((u64)40000000<<20,ctx+20);
 put_unaligned_be32(mt7915_iq_format_word(bits),ctx+28);
 return vrt_parse(ctx,sizeof(ctx),&st,&pkt)==1 && st.bits==(unsigned)bits && st.packed==(bits%8!=0);
}
int main(void) {
 struct sk_buff skb; struct skb_seq_state st={.skb=&skb};
 static u8 out[8192+64], expected[8192+64];
 for(unsigned i=0;i<sizeof(skb.data);i++) skb.data[i]=rand(); /* spare bits too */
 for(unsigned f=0;f<4;f++) {   /* whole groups of eight samples only */
  st.split=8192; memset(out,0xa5,sizeof(out));
  if(mt7915_iq_convert(&skb,&st,0,12,out,formats[f],4)!=-EINVAL || out[0]!=0xa5) {
   fprintf(stderr,"a count of 12 was accepted at %d bits\n",formats[f]);return 6;}
 }
 for(unsigned f=0;f<4;f++) {
  int bits=formats[f];
  if(!check_format_word(bits)) {fprintf(stderr,"parser rejects format word for %d bits\n",bits);return 3;}
  for(unsigned stride=4;stride<=8;stride+=4) {
   unsigned total=8192/stride, bytes=total*bits/4;
   memset(expected,0,sizeof(expected));
   for(unsigned i=0;i<total;i++) {
    u32 v=get_unaligned_le32(skb.data+44+i*stride);
    if(bits==8) {expected[i*2]=v>>22;expected[i*2+1]=v>>6;}
    else if(bits==16) put_unaligned_be32((v<<2)&0xfffcfffc,expected+i*4);
    else {int drop=14-bits;                      /* keep the top bits */
          put_bits(expected,i*2*bits,(v>>(16+drop))&((1u<<bits)-1),bits);
          put_bits(expected,i*2*bits+bits,(v>>drop)&((1u<<bits)-1),bits);}
   }
   for(st.split=1;st.split<3000;st.split++) {
    memset(out,0xa5,sizeof(out));
    for(unsigned i=0;i<total;) {
     unsigned n=min(packet_samples(bits),total-i);
     if(mt7915_iq_convert(&skb,&st,i*stride,n,out+i*bits/4,bits,stride)) return 1;
     i+=n;
    }
    if(memcmp(out,expected,bytes)) {fprintf(stderr,"bad split %u bits %d stride %u\n",st.split,bits,stride);return 2;}
    /* The host parser must recover every I and Q, to the bits that were sent. */
    if(bits%8) for(unsigned i=0;i<total;i++) {
     struct vrt_state sent={.bits=bits,.packed=1};
     u32 v=get_unaligned_le32(skb.data+44+i*stride), keep=0x3fff&~((1u<<(14-bits))-1);
     int gi,gq; vrt_sample(&sent,out,i,&gi,&gq);
     if(gi!=(int)(((v>>16)&keep)^0x2000)-0x2000 || gq!=(int)((v&keep)^0x2000)-0x2000) {
      fprintf(stderr,"parser misreads sample %u at %d bits\n",i,bits);return 5;}
    }
    /* Conversion may scribble only the documented tail slack, and only when packing. */
    for(unsigned i=bytes+(bits%8?MT7915_IQ_PACK_SLACK:0);i<sizeof(out);i++)
     if(out[i]!=0xa5) {fprintf(stderr,"overrun at +%u bits %d\n",i-bytes,bits);return 4;}
   }
  }
 }
 puts("fragment conversion: four formats, both strides, 2999 fragment sizes each passed");
}
'''
with tempfile.TemporaryDirectory() as td:
    p=Path(td); (p/'test.c').write_text(prefix+s+suffix)
    cc=shlex.split(os.environ.get('CC','cc'))
    subprocess.run([*cc,'-O2','-g','-Wall','-Werror','-fsanitize=address,undefined',
                    '-I',str(root/'host/stream'),'-I',str(root/'kernel/mt7915-icap'),
                    str(p/'test.c'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
