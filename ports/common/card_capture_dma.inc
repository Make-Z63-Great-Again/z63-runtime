/* Translation for QEMU diagnostic DMA buffers. */
#if Z63_LIVE_PHOTO_QEMU || Z63_HSFC_RAW_QEMU || Z63_OPEN_GATE_QEMU
static uint64_t diag_translate(uintptr_t addr, unsigned write){
 uint64_t par;
 if(write)__asm__ volatile("at s1e1w,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(addr):"memory");
 else __asm__ volatile("at s1e1r,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(addr):"memory");
 return par&1 ? 0 : (par&0xfffffffff000ULL)|(addr&4095);
}
static uint64_t diag_ram(const void *ptr,size_t bytes,unsigned write){
 uintptr_t va=(uintptr_t)ptr;
 if(!va||!bytes||bytes>0x400000||bytes-1>UINTPTR_MAX-va)return 0;
 uint64_t pa=diag_translate(va,write);
 if(pa<0xa00000000ULL||pa>=0xa40000000ULL||bytes>0xa40000000ULL-pa)return 0;
 for(size_t n=4096-(va&4095);n<bytes;n+=4096)
  if(diag_translate(va+n,write)!=pa+n)return 0;
 return pa;
}
static uint64_t diag_bus(uint32_t lo,uint32_t hi){
 uint64_t bus=lo|((uint64_t)(hi&15)<<32);
 return (bus>>34)==3 ? bus-0x400000000ULL : bus;
}
#endif
#if Z63_LIVE_PHOTO_QEMU || Z63_OPEN_GATE_QEMU
typedef struct {
    uint64_t y, uv;
    uint32_t w, h, ys, cs;
} diag_nv12_t;

static int diag_nv12(diag_nv12_t *frame)
{
    for (unsigned unit = 0; unit < 2; ++unit) {
        volatile uint32_t *r = (void *)(unit ? 0x15480000ULL : 0x15484000ULL);
        if ((r[0x1200/4] & 3) != 3 || (r[0x100/4] & 3) != 3 ||
            (r[0x200/4] & 31) != 4) continue;
        uint32_t size = r[0x208/4], ylo = r[0x210/4], yhi = r[0x214/4];
        uint32_t clo = r[0x230/4], chi = r[0x234/4];
        *frame = (diag_nv12_t){
            diag_bus(ylo, yhi), diag_bus(clo, chi), size & 65535,
            (size >> 16) & 16383, r[0x250/4] & 65535, r[0x254/4] & 65535,
        };
        if (r[0x208/4] == size && r[0x210/4] == ylo && r[0x214/4] == yhi &&
            r[0x230/4] == clo && r[0x234/4] == chi) return 1;
    }
    return 0;
}
#endif
