// Opaque and premultiplied sprite spans. These are accelerators for selected
// straight runs of generated instructions, not replacements for game objects.
// The original last iteration, row/clip code, function prologue/epilogue,
// direction, FPU state and clocks are always retained.
//
// The renderer computes k=(opacity*alpha)>>4 and applies the signed high
// product of (source-destination)<<4 and k. A naive /255 or rounded lerp is
// NOT equivalent. Keep exact MMX lane semantics, including the alpha lane.

typedef struct {
    uint64_t delta;
    uint32_t output, k;
    bool touched;
} IgLastPartial;

static inline uint32_t ig_load(const uint8_t *src) {
    uint32_t v; memcpy(&v,src,sizeof(v)); return v;
}
static inline void ig_store(uint8_t *dst,uint32_t v) {
    memcpy(dst,&v,sizeof(v));
}
static inline void ig_alpha_pixel(uint8_t *p, uint32_t src, uint32_t opacity,
                                  IgLastPartial *last) {
    const uint32_t alpha=src>>24;
    if (!alpha || !opacity) return;
    if (alpha==255 && opacity==255) { ig_store(p,src); return; }
    uint32_t k=(opacity*alpha)>>4;
    uint64_t dst=ig_punpcklbw(ig_load(p),0);
    uint64_t d=ig_psubsw(ig_punpcklbw(src,0),dst);
    d=ig_pmulhw(ig_psllw4(d,4),k*UINT64_C(0x0001000100010001));
    uint32_t pixel=(uint32_t)ig_packuswb(ig_paddsw(dst,d),0);
    ig_store(p,pixel);
    last->delta=d; last->k=k; last->output=pixel; last->touched=true;
}
#if defined(IGGLE_PAIR_SPANS) && (defined(__ARM_NEON) || defined(__aarch64__))
// Two complete MMX samples per NEON packet. All intermediate ranges match the
// scalar path: signed differences fit int16, the x16/product fits int32, and
// narrowing discards the low 16 bits without rounding.
static inline void ig_alpha_pair(uint8_t *p, uint8x8_t source, uint32_t opacity,
                                 IgLastPartial *last) {
    const uint32x2_t packed = vreinterpret_u32_u8(source);
    const uint32x2_t alpha = vshr_n_u32(packed,24);
    const uint32_t a0=vget_lane_u32(alpha,0), a1=vget_lane_u32(alpha,1);
    if (!(a0|a1) || !opacity) return;
    if (opacity==255 && (a0&a1)==255u) { vst1_u8(p,source); return; }
    const unsigned k0=(opacity*a0)>>4, k1=(opacity*a1)>>4;
    const uint8x8_t old=vld1_u8(p);
    const int16x8_t delta=vshlq_n_s16(vreinterpretq_s16_u16(vsubl_u8(source,old)),4);
    const int16x4_t d0=vshrn_n_s32(vmull_n_s16(vget_low_s16(delta),(int16_t)k0),16);
    const int16x4_t d1=vshrn_n_s32(vmull_n_s16(vget_high_s16(delta),(int16_t)k1),16);
    uint32x2_t out=vreinterpret_u32_u8(vqmovun_s16(vaddq_s16(vreinterpretq_s16_u16(vmovl_u8(old)),
                                                        vcombine_s16(d0,d1))));
    // Zero alpha already yields k=0 and an unchanged destination. The
    // full-opacity shortcut is not equivalent to the mixed blend formula.
    if (opacity==255) out=vbsl_u32(vceq_u32(alpha,vdup_n_u32(255)),packed,out);
    vst1_u8(p,vreinterpret_u8_u32(out));
    if (a1 && !(opacity==255 && a1==255)) {
        last->delta=vget_lane_u64(vreinterpret_u64_s16(d1),0);
        last->k=k1; last->output=vget_lane_u32(out,1); last->touched=true;
    } else if (a0 && !(opacity==255 && a0==255)) {
        last->delta=vget_lane_u64(vreinterpret_u64_s16(d0),0);
        last->k=k0; last->output=vget_lane_u32(out,0); last->touched=true;
    }
}
#endif
static inline void ig_alpha_run(Cpu *cpu) {
    // At this label EDX was just assigned a positive row width from EBP.
    uint32_t n=cpu->edx;
    if(n<4u || n>4096u || !ig_span(cpu->edi,4u)) return;
    const uint32_t bytes=n*4u, sp=cpu->esp;
    if(!ig_span(cpu->esi,bytes)||!ig_span(cpu->ebx,bytes) ||
        !ig_separate(cpu->esi,bytes,cpu->ebx,bytes) ||
        !ig_separate(cpu->ebx,bytes,cpu->edi,4) ||
        !ig_separate(cpu->esi,bytes,sp,0x30) ||
        !ig_separate(cpu->ebx,bytes,sp,0x30) ||
        !ig_separate(cpu->edi,4,sp,0x30)) return;
    const uint32_t opacity=recomp_read32(cpu->edi);
    if(opacity>255u) return;
    const uint8_t *restrict s=recomp_ptr(cpu->esi);
    uint8_t *restrict d=recomp_ptr(cpu->ebx);
    IgLastPartial last={0};
    uint32_t i=0;
    if(opacity==255u) {
        // Fast uniform runs. Compare alpha bytes from unaligned-safe loads.
        // This also avoids fetching the destination for most opaque tiles.
        for(;i+16u<=bytes-4u;i+=16u) {
            uint32_t p0=ig_load(s+i),p1=ig_load(s+i+4),p2=ig_load(s+i+8),p3=ig_load(s+i+12);
            if (!((p0|p1|p2|p3)>>24)) continue;
            if (((p0&p1&p2&p3)>>24)==255u) {
                memcpy(d+i,s+i,16);continue;
            }
#if defined(IGGLE_PAIR_SPANS) && (defined(__ARM_NEON) || defined(__aarch64__))
            ig_alpha_pair(d+i,vcreate_u8((uint64_t)p0|((uint64_t)p1<<32)),opacity,&last);
            ig_alpha_pair(d+i+8,vcreate_u8((uint64_t)p2|((uint64_t)p3<<32)),opacity,&last);
#else
            ig_alpha_pixel(d+i,p0,opacity,&last);
            ig_alpha_pixel(d+i+4,p1,opacity,&last);
            ig_alpha_pixel(d+i+8,p2,opacity,&last);
            ig_alpha_pixel(d+i+12,p3,opacity,&last);
#endif
        }
    }
    if(opacity) {
#if defined(IGGLE_PAIR_SPANS) && (defined(__ARM_NEON) || defined(__aarch64__))
        for(;i+8u<=bytes-4u;i+=8u) ig_alpha_pair(d+i,vld1_u8(s+i),opacity,&last);
#endif
        for(;i<bytes-4u;i+=4u) ig_alpha_pixel(d+i,ig_load(s+i),opacity,&last);
    }
    if (last.touched) {
        // The only live MMX writes before the final pixel are from the last
        // nontrivial blend. Preserve its exact values even if later skipped.
        recomp_write32(sp+0x14,last.k);
        cpu->mm[0]=last.delta;
        cpu->mm[1]=last.output;
        cpu->mm[2]=last.k*UINT64_C(0x00010001);
        cpu->mm[3]=last.k*UINT64_C(0x0001000100010001);
        cpu->mm[5]=0;
    }
    cpu->esi+=bytes-4u;cpu->ebx+=bytes-4u;cpu->edx=1;
    recomp_write32(sp+0x24,cpu->esi);
    recomp_write32(sp+0x28,cpu->ebx);
}

static inline uint64_t ig_scale(uint64_t lanes, uint64_t weight) {
    return ig_psrlw8(ig_pmullw(lanes,weight),8);
}
static inline void ig_shift_run(Cpu *cpu) {
    // Shifted sprites use a 1000-pixel temporary line. EDX/EDI hold the
    // previous line's current and next values before the line is updated.
    // Leave the final sample in the translated loop to regenerate MMX state.
    const uint32_t sp=cpu->esp;
    const uint32_t n=recomp_read32(sp+0x1c);
    if (n<4u || n>=999u || cpu->ecx!=sp+0x38u || cpu->mm[4] ||
        !ig_span(cpu->ebx,4) || !ig_span(sp,0xff8)) return;
    uint32_t src=recomp_read32(sp+0x18),dst=recomp_read32(sp+0xc);
    uint32_t bytes=n*4u;
    if(!ig_span(src,bytes)||!ig_span(dst,bytes)||
        !ig_separate(src,bytes,dst,bytes) ||
        !ig_separate(dst,bytes,cpu->ebx,4) ||
        !ig_separate(src,bytes,sp,0xff8)||
        !ig_separate(dst,bytes,sp,0xff8)||
        !ig_separate(cpu->ebx,4,sp,0xff8)) return;
    const uint32_t opacity=recomp_read32(cpu->ebx);
    if(opacity>255u)return;
    const uint64_t w1=recomp_read64(sp+0xfd8), w2=recomp_read64(sp+0xfe8),
                   w3=recomp_read64(sp+0xfe0);
    const uint8_t *restrict s=recomp_ptr(src);
    uint8_t *restrict d=recomp_ptr(dst);
    uint8_t *restrict strip=recomp_ptr(cpu->ecx);
    uint32_t prev=cpu->edx, next=cpu->edi;
    uint64_t carry=cpu->mm[6];
    IgLastPartial last={0};
    uint32_t i=0;
#if defined(IGGLE_PAIR_SPANS) && (defined(__ARM_NEON) || defined(__aarch64__))
    const uint16x4_t lane1=vcreate_u16(w1), lane2=vcreate_u16(w2), lane3=vcreate_u16(w3);
    const uint16x8_t weight1=vcombine_u16(lane1,lane1), weight2=vcombine_u16(lane2,lane2),
                     weight3=vcombine_u16(lane3,lane3);
    for(; i+8u<=bytes-4u; i+=8u) {
        const uint16x8_t p=vmovl_u8(vld1_u8(s+i));
        const uint16x8_t one=vshrq_n_u16(vmulq_u16(p,weight1),8);
        const uint16x8_t two=vshrq_n_u16(vmulq_u16(p,weight2),8);
        const uint16x8_t three=vshrq_n_u16(vmulq_u16(p,weight3),8);
        const uint16x8_t left=vqsubq_u16(vqsubq_u16(vqsubq_u16(p,one),two),three);
        const uint16x8_t old=vmovl_u8(vcreate_u8((uint64_t)prev|((uint64_t)next<<32)));
        const uint16x8_t paircarry=vcombine_u16(vcreate_u16(carry),vget_low_u16(three));
        const uint8x8_t sample=vqmovun_s16(vreinterpretq_s16_u16(vqaddq_u16(vqaddq_u16(old,left),paircarry)));
        const uint32x2_t aa=vreinterpret_u32_u8(vqmovn_u16(one));
        const uint32x2_t bb=vreinterpret_u32_u8(vqmovn_u16(two));
        // Snapshot the two future stack values at the same effective points
        // as the original sliding window, before strip[i+8] is overwritten.
        prev=ig_load(strip+i+8);
        next=ig_load(strip+i+12);
        ig_store(strip+i,ig_load(strip+i)+vget_lane_u32(bb,0));
        ig_store(strip+i+4,vget_lane_u32(aa,0)+vget_lane_u32(bb,1));
        ig_store(strip+i+8,vget_lane_u32(aa,1));
        carry=vget_lane_u64(vreinterpret_u64_u16(vget_high_u16(three)),0);
        ig_alpha_pair(d+i,sample,opacity,&last);
    }
#endif
    for(;i<bytes-4u;i+=4u) {
        uint64_t p=ig_punpcklbw(ig_load(s+i),0);
        uint64_t one=ig_scale(p,w1),two=ig_scale(p,w2),three=ig_scale(p,w3);
        uint64_t left=ig_psubusw(ig_psubusw(ig_psubusw(p,one),two),three);
        uint64_t sum=ig_paddusw(ig_paddusw(ig_punpcklbw(prev,0),left),carry);
        // The original uses a 32-bit addition here, not saturating bytes.
        ig_store(strip+i,ig_load(strip+i)+(uint32_t)ig_packuswb(two,0));
        ig_store(strip+i+4,(uint32_t)ig_packuswb(one,0));
        carry=three;
        prev=next;
        next=ig_load(strip+i+8);
        ig_alpha_pixel(d+i,(uint32_t)ig_packuswb(sum,0),opacity,&last);
    }
    if(last.touched)recomp_write32(sp+0x2c,last.k);
    cpu->mm[6]=carry;
    cpu->edx=prev;cpu->edi=next;
    cpu->ecx+=bytes-4u;
    recomp_write32(sp+0x18,src+bytes-4u);
    recomp_write32(sp+0xc,dst+bytes-4u);
    recomp_write32(sp+0x1c,1);
}
