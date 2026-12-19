/* C2.01 QEMU MODEL ONLY. Default off; never a hardware/ANAND binding.
 * The fixture stores NISI unit N in physical page N (2048+64 backing).
 * li-image= loads RAM and does NOT populate this device; attach a disposable
 * nand= fixture explicitly. Real ANAND translation is deliberately unsupported.
 *
 * The audited physical leaf at 0x4118AAF0 uses shared scratch and OEM recovery
 * edges. Instead this model adapter uses private DMA and the documented READ
 * selector only. It never calls the logical reader, mount/init or maintenance.
 * No erase/program, reset, repair, retry or error-recovery command exists here.
 * Serial action ownership suffices ONLY for the isolated synchronous QEMU
 * fixture with no stock NAND owner active. See research/docs/NOR_NAND_READ_AUDIT.md. */
#define NAND_REG(off) (*(volatile uint32_t *)(0x17800000ULL+(off)))
#define NAND_MAIN 2048u
#define NAND_DMA_BYTES 2112u /* whole 64B lines, includes 24 control bytes */
static int nand_writable(uintptr_t p,size_t len){
 uintptr_t base=(uintptr_t)STATE->action_stack;
 if(!STATE->action_busy||!base||p<base||p-base>NOR_STACK_BYTES||
    len>NOR_STACK_BYTES-(p-base))return 0;
 for(uintptr_t a=p&~4095ULL;a<=((p+len-1)&~4095ULL);a+=4096){
  uint64_t par;
  __asm__ volatile("at s1e1w,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(a):"memory");
  if((par&1)||(par&0xfffffffff000ULL)!=a)return 0;
 }
 return 1;
}
static int32_t nand_read(uint64_t offset,void *buffer,size_t len){
 if(!C200_NAND_QEMU_TEST)return Z63_ERR_UNSUPPORTED;
 /* Require the explicit disposable-fixture task isolation branch. This is
  * installed only in the /tmp EG copy, never by the port or production loader.
  * Otherwise stock ANAND would format the raw fixture during boot. */
 /* C2.01 stock preimage is BL 0x4118a928 (0x94106580); fixture
  * B +0x24 resumes completion at 0x40d7134c. No OEM helper is called. */
 if(*(const uint32_t *)0x40d71328ULL!=0x14000009u)return Z63_ERR_UNSUPPORTED;
 if(!buffer||len!=NAND_MAIN||(offset&(NAND_MAIN-1))||
    offset>=NOR_SIZE||len>NOR_SIZE-offset)return Z63_ERR_INVALID;
 if(!nand_writable((uintptr_t)buffer,len))return Z63_ERR_DENIED;
 /* This allocation is separate from module, GUI and action stack storage.
  * All cache lines touched by DMA belong exclusively to this bounce buffer. */
 if(!STATE->nand_dma){
  void *raw=ALLOC(NAND_DMA_BYTES+63,0);if(!raw)return Z63_ERR_NOMEM;
  STATE->nand_dma=(void *)(((uintptr_t)raw+63)&~63ULL);
 }
 uintptr_t dma=(uintptr_t)STATE->nand_dma;uint64_t physical=0;
 for(uintptr_t a=dma&~4095ULL;a<=((dma+NAND_DMA_BYTES-1)&~4095ULL);a+=4096){
  uint64_t par;
  __asm__ volatile("at s1e1w,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(a):"memory");
  if(par&1)return Z63_ERR_DENIED;
  uint64_t pa=par&0xfffffffff000ULL;
  if(!physical)physical=pa+(dma&4095);
  if(pa!=((physical&~4095ULL)+(a-(dma&~4095ULL))))return Z63_ERR_DENIED;
 }
 /* Explicit PA -> model bus translation, never truncate a host VA. */
 if(physical<0xa00000000ULL||physical>0xa40000000ULL-NAND_DMA_BYTES)
  return Z63_ERR_DENIED;
 uint32_t bus=(uint32_t)(0x40000000ULL+physical-0xa00000000ULL);
 if((bus&63)||NAND_REG(0x424)!=(64u|(1u<<20))||
    NAND_REG(0x428)!=(2048u|(64u<<16))||NAND_REG(0x120)||
    NAND_REG(0x138)||NAND_REG(0x128)||NAND_REG(0x14c))return Z63_ERR_BUSY;
 uint32_t cfg0=NAND_REG(0x400),cfg1=NAND_REG(0x404);
 for(uintptr_t a=dma;a<dma+NAND_DMA_BYTES;a+=64)
  __asm__ volatile("dc civac,%0"::"r"(a):"memory");
 __asm__ volatile("dsb sy":::"memory");
 NAND_REG(0x400)=2;NAND_REG(0x404)=(1048u<<16)|1024u;
 NAND_REG(4)=(uint32_t)(offset/NAND_MAIN);NAND_REG(8)=bus;
 /* Constant READ, polled, no interrupt: no operation selector from a module. */
 NAND_REG(0)=0x40202200u;
 __asm__ volatile("dsb sy":::"memory");
 uint32_t status=NAND_REG(0x14);
 NAND_REG(0x400)=cfg0;NAND_REG(0x404)=cfg1;
 if(status!=(1u<<15))return Z63_ERR_IO;
 for(uintptr_t a=dma;a<dma+NAND_DMA_BYTES;a+=64)
  __asm__ volatile("dc ivac,%0"::"r"(a):"memory");
 __asm__ volatile("dsb sy":::"memory");
 memcpy(buffer,(void *)dma,len);return (int32_t)len;
}
