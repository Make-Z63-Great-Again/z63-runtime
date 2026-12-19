/* Called only by the boot owner. No unrelated data shares a DMA cache line.
 * C2.01 stock card wrappers take a CPU pointer and a separate count pointer. */
static void card_sync(void *buffer, uint32_t count)
{
    uintptr_t base=(uintptr_t)buffer;
    __asm__ volatile("dsb sy" ::: "memory");
    for(uint32_t off=0;off<count;off+=64)
        __asm__ volatile("dc civac,%0" :: "r"(base+off) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

static int32_t card_receive(int32_t fd, void *out, uint32_t size, uint32_t *got)
{
    board_t *b=(board_t *)STATE;
    *got=0;
    while(*got<size) {
        uint32_t n=size-*got, done=0;
        if(n>sizeof(b->rx)) n=sizeof(b->rx);
        card_sync(b->rx,n);
        int32_t rc=CARD_READ(fd,b->rx,n,&done);
        card_sync(b->rx,n);
        if(rc || done>n) return rc ? rc : Z63_ERR_IO;
        memcpy((uint8_t *)out+*got,b->rx,done);
        *got+=done;
        if(done<n) break;
    }
    return 0;
}
