/* Shared display-controller reader. Only addresses in identity-mapped DRAM
 * are read; every source page must also pass the EL1 translation probe. */
static z63_status_t liveview_luma(uint8_t *out,uint32_t mw,uint32_t mh,uint32_t *ow,uint32_t *oh){
 if(!out||!ow||!oh||!mw||!mh||mw>480||mh>360)return Z63_ERR_INVALID;
 *ow=*oh=0;
 if(display_menu_open())return Z63_ERR_UNAVAILABLE;
 for(unsigned i=0;i<2;i++){
  volatile const uint32_t *r=(void *)(i?0x15480000ULL:0x15484000ULL);
  uint32_t *a=STATE->probe[i];
  a[0]++;a[1]=r[0x1200/4];a[2]=r[0x2200/4];a[3]=r[0x2640/4];
  a[4]=r[0x2400/4];a[5]=r[0x2440/4];a[6]=r[0x2444/4];a[7]=r[0x2500/4];a[8]=r[0x2504/4];
  a[9]=r[0x2580/4];a[10]=r[0x25c0/4];a[11]=r[0x2204/4];a[12]=r[0x2600/4];a[13]=r[0x2208/4];
 }
 int rotated=0;
 for(unsigned unit=0;unit<2;unit++){
  volatile uint32_t *r=(void *)(unit?0x15480000ULL:0x15484000ULL);
  if((r[0x1200/4]&3)!=3||(r[0x100/4]&3)!=3||(r[0x200/4]&31)!=4)continue;
  uint32_t size=r[0x208/4],w=size&65535,h=(size>>16)&16383,ys=r[0x250/4]&65535;
  uint32_t lo=r[0x210/4],hi=r[0x214/4];
  uint64_t bus=lo|((uint64_t)(hi&15)<<32);
  if((bus>>34)==3)bus-=0x400000000ULL;
  uint64_t len=(uint64_t)ys*h;
  if(!w||!h||ys<w||bus<0xa00000000ULL||bus>=0xa80000000ULL||len>0xa80000000ULL-bus)continue;
  int valid=1;
  for(uint64_t p=bus&~4095ULL;p<=((bus+len-1)&~4095ULL);p+=4096){
   uint64_t par;__asm__ volatile("at s1e1r,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(p):"memory");
   if((par&1)||(par&0xfffffffff000ULL)!=p){valid=0;break;}
  }
  if(!valid)continue;
  uint32_t dw=w<mw?w:mw,dh=(uint64_t)h*dw/w;
  if(dh>mh){dh=mh;dw=(uint64_t)w*dh/h;}
  if(!dw||!dh)continue;
  const uint8_t *src=(const uint8_t *)(uintptr_t)bus;
  uint32_t step=w/dw,remainder=w%dw;
  for(uint32_t y=0;y<dh;y++){
   uint32_t sy=(uint32_t)((uint64_t)y*h/dh);
   const uint8_t *row=src+(uint64_t)sy*ys;
   const uint8_t *row2=(sy+1<h)?(row+ys):row;
   uint32_t sx=0,error=0;
   for(uint32_t x=0;x<dw;x++){
    uint32_t sx2=(sx+1<w)?(sx+1):sx;
    *out++=(uint8_t)(((uint32_t)row[sx]+row[sx2]+row2[sx]+row2[sx2]+2u)>>2);
    sx+=step;error+=remainder;
    if(error>=dw){sx++;error-=dw;}
   }
  }
  out-=dw*dh;
  /* A resolution/mode change should be retried without dropping the overlay. */
  if(r[0x208/4]!=size){rotated=1;continue;}
  *ow=dw;*oh=dh;return Z63_OK;
 }
 return rotated?Z63_ERR_BUSY:Z63_ERR_UNAVAILABLE;
}

/* Generic per-image periodic callbacks, published with the menu transaction.
 * Register NULL with the same ctx to cancel synchronously before image unload.
 * Callbacks and native menu events are serialized on the stock polling task. */
static z63_status_t host_poll_register(void (*callback)(void *),void *ctx,uint32_t ms){
 if(!callback){
  for(unsigned i=0;i<STATE->menu_count;i++)if(STATE->menu[i].user_ctx==ctx){
   STATE->menu[i].on_change=NULL;STATE->menu[i].user_ctx=NULL;
   STATE->menu[i].label=NULL;STATE->menu[i].option_labels=NULL;
  }
  for(unsigned i=0;i<sizeof(STATE->dynamic_registration)/sizeof(STATE->dynamic_registration[0]);i++)
   if(STATE->dynamic_registration[i].user_ctx==ctx)
    memset(&STATE->dynamic_registration[i],0,sizeof(STATE->dynamic_registration[i]));
  if(STATE->native_lists_installed)(void)native_lists_publish();
  for(unsigned i=0;i<MODULE_CAPACITY;i++)if(STATE->periodic[i].ctx==ctx){
   STATE->periodic[i].callback=NULL;STATE->periodic[i].ctx=NULL;
  }
  return Z63_OK;
 }
 unsigned i=STATE->executions;
 if(i>=MODULE_CAPACITY||!STATE->initializing_text||ms<100||ms>60000)return Z63_ERR_INVALID;
 uintptr_t pc=(uintptr_t)callback;
 if(pc<STATE->initializing_text||pc-STATE->initializing_text>=STATE->initializing_size)return Z63_ERR_DENIED;
 STATE->periodic[i]=(host_periodic_t){callback,ctx,0,ms,0};return Z63_OK;
}
static int host_poll_ready(void){
 uint64_t now=ble_uptime_ms();
 for(unsigned i=0;i<MODULE_CAPACITY;i++)if(STATE->periodic[i].published&&STATE->periodic[i].callback&&now>=STATE->periodic[i].next)return 1;
 return 0;
}
static void host_poll_run(void){
 uint64_t now=ble_uptime_ms();
 for(unsigned i=0;i<MODULE_CAPACITY;i++){
  host_periodic_t *p=&STATE->periodic[i];
  if(!p->published||!p->callback||now<p->next)continue;
  STATE->periodic_running=1;
  p->callback(p->ctx);
  STATE->periodic_running=0;
  p->next=ble_uptime_ms()+p->interval;
 }
}
