/* C2.01 emulation-only raw NOR reader. See research/docs/NOR_NAND_READ_AUDIT.md.
 * OEM writer exclusion is NOT established for hardware. The default build
 * fails closed; explicit C200_NOR_QEMU_TEST=1 enables the isolated QEMU test.
 * No OEM flash helper or controller write is used anywhere in this adapter. */
#ifndef C200_NOR_QEMU_TEST
#define C200_NOR_QEMU_TEST 0
#endif
#ifndef C200_NAND_QEMU_TEST
#define C200_NAND_QEMU_TEST 0
#endif
#define NOR_SIZE 0x8000000ULL
#define NOR_ALIAS 0x48000000ULL
#define NOR_STACK_BYTES 65536u
#define NOR_W 916u
#define NOR_H 600u
#define NOR_PIXELS (NOR_W*NOR_H)
#define NOR_PLANE_BANK_BYTES ((3*NOR_PIXELS+63u)&~63u)
#define NOR_REG(off) (*(volatile uint32_t *)(0x15484000ULL+(off)))

/* Independently matched C2.01 polling loop: 0x40327698 is B -16
 * (0x17fffffc), resuming at 0x40327688; only the sleep BL moved.
 * Keep this symbol hidden: its address must resolve without an XIP GOT. */
extern void c201_action_trampoline(void) __attribute__((visibility("hidden")));
static int action_install(int ble){
 if(!ble&&!C200_NOR_QEMU_TEST&&!C200_NAND_QEMU_TEST)return 1;
 uint32_t branch=0x14000000u|((((uintptr_t)c201_action_trampoline-0x40327698ULL)/4)&0x3ffffff);
 uint32_t old=*(const uint32_t *)0x40327698ULL;
 if(old==branch)return 1;
 if(old!=0x17fffffcu)return 0;
 *(uint32_t *)(0x40327698ULL+DELTA)=branch;
 z63_c201_cache_sync_exec((void *)(0x40327698ULL+DELTA),4);return 1;
}
static z63_status_t action_queue(void (*action)(void *),void *ctx){
 if(!C200_NOR_QEMU_TEST&&!C200_NAND_QEMU_TEST)return Z63_ERR_UNSUPPORTED;
 if(!action||STATE->action_busy||STATE->action_ready)return Z63_ERR_BUSY;
 if(!STATE->action_stack){
  STATE->action_stack=ALLOC(NOR_STACK_BYTES+16,0);
  if(!STATE->action_stack)return Z63_ERR_NOMEM;
 }
 STATE->pending_action=action;STATE->pending_ctx=ctx;
 __atomic_store_n(&STATE->action_ready,1,__ATOMIC_RELEASE);return Z63_OK;
}
/* Called from the stock task polling trampoline, after the UI event returns.
 * The stack is private heap RAM, never Loader/module/Port state or GUI stack. */
static void overlay_service(void);
static int my_menu_due(void){
 return __atomic_load_n(&STATE->my_menu_pending,__ATOMIC_ACQUIRE)==1 &&
        ble_uptime_ms()>=__atomic_load_n(&STATE->menu_next_ms,__ATOMIC_RELAXED);
}
uintptr_t c201_action_stack(void){
 if(SYSCTRL_STATE==2u||SYSCTRL_SHUTDOWN_PENDING!=0u||SYSCTRL_POWER_DOWN_DONE!=0u){
  c201_shutdown_unhook();
  return 0;
 }
 if(!STATE->action_busy)overlay_service();
 if(STATE->action_busy||(!__atomic_load_n(&STATE->action_ready,__ATOMIC_ACQUIRE)&&!my_menu_due()&&!ble_poll_ready()&&!host_poll_ready()))return 0;
 return ((uintptr_t)STATE->action_stack+NOR_STACK_BYTES)&~15ULL;
}
void c201_action_run(void){
 STATE->action_busy=1;__atomic_store_n(&STATE->action_ready,0,__ATOMIC_RELEASE);
 void (*action)(void *)=STATE->pending_action;void *ctx=STATE->pending_ctx;
 if(action){STATE->nor_bytes=0;action(ctx);}
 STATE->pending_action=NULL;STATE->pending_ctx=NULL;
 uint32_t expected=1;
 if(my_menu_due() && __atomic_compare_exchange_n(&STATE->my_menu_pending,&expected,2,0,
                                                __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
  int done=resident_state()!=NULL || publish_my_menu();
  __atomic_store_n(&STATE->menu_next_ms,ble_uptime_ms()+500,__ATOMIC_RELAXED);
  __atomic_store_n(&STATE->my_menu_pending,done?0:1,__ATOMIC_RELEASE);
 }
 ble_poll();
 host_poll_run();
 STATE->action_busy=0;
}
static int nor_map(void){
 if(!C200_NOR_QEMU_TEST)return 0;
 if(STATE->nor_mapping)return 1;
 uint64_t ttbr,mair;
 __asm__ volatile("mrs %0,ttbr0_el1\n mrs %1,mair_el1":"=r"(ttbr),"=r"(mair));
 volatile uint64_t *l1=(void *)(ttbr&0xfffffffff000ULL);
 uint64_t d=l1[1];if((d&3)!=3)return 0;
 volatile uint64_t *l2=(void *)(d&0xfffffffff000ULL);
 unsigned attr=8;
 for(unsigned i=0;i<8;i++)if(((mair>>(8*i))&255)==0){attr=i;break;}
 if(attr==8)return 0;
 for(unsigned i=0;i<64;i++)if(l2[64+i])return 0;
 /* Device-nGnRnE, EL1 read-only, AF, outer shareable, PXN+UXN. */
 for(unsigned i=0;i<64;i++)l2[64+i]=(0x40000000ULL+(i<<21))|
   (3ULL<<53)|(2u<<6)|(2u<<8)|(1u<<10)|(attr<<2)|1;
 __asm__ volatile("dsb ishst\n tlbi vmalle1is\n dsb ish\n isb":::"memory");
 STATE->nor_mapping=1;return 1;
}
static int32_t nor_read(uint64_t offset,void *buffer,size_t len){
 uintptr_t dst=(uintptr_t)buffer,base=(uintptr_t)STATE->action_stack;
 if(!buffer||!len||len>4096||offset>NOR_SIZE||len>NOR_SIZE-offset)
  return Z63_ERR_INVALID;
 /* Only the private host-owned action stack may receive NOR bytes. */
 if(!STATE->action_busy||!base||dst<base||dst-base>NOR_STACK_BYTES||
    len>NOR_STACK_BYTES-(dst-base))return Z63_ERR_DENIED;
 if(!nor_map())return Z63_ERR_UNSUPPORTED;
 /* Validate both source and destination translations before any data access.
  * AT does not fault on invalid mappings. Every touched page is checked. */
 for(uintptr_t p=dst&~4095ULL;p<=((dst+len-1)&~4095ULL);p+=4096){
  uint64_t par;__asm__ volatile("at s1e1w,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(p):"memory");
  if((par&1)||((par&0xfffffffff000ULL)!=(p&~4095ULL)))return Z63_ERR_DENIED;
 }
 for(uint64_t off=offset&~4095ULL;off<=((offset+len-1)&~4095ULL);off+=4096){
  uint64_t par;uintptr_t src=NOR_ALIAS+off;
  __asm__ volatile("at s1e1r,%1\n isb\n mrs %0,par_el1":"=r"(par):"r"(src):"memory");
  if((par&1)||(par&0xfffffffff000ULL)!=0x40000000ULL+off)return Z63_ERR_DENIED;
 }
 const volatile uint8_t *src=(const volatile uint8_t *)(NOR_ALIAS+offset);
 uint8_t *out=buffer;for(size_t i=0;i<len;i++)out[i]=src[i];
 STATE->nor_bytes+=len;return (int32_t)len;
}
static int display_menu_open(void){
 const uint8_t *menu=native_current_menu();
 return menu&&*(const uint16_t *)menu==2;
}
static int display_imenu_open(void){
 const uint8_t *menu=native_current_menu();
 if(!menu)return 0;
 uint16_t grp=*(const uint16_t *)menu,id=*(const uint16_t *)(menu+2);
 return (grp==4u||grp==5u)&&id==0x65du;
}
static int gps_imenu_should_show(void){
 return !__atomic_load_n(&STATE->overlay_liveview,__ATOMIC_ACQUIRE)&&
        display_imenu_open()&&
        (STATE->ble.scan_wanted||GPS_STATUS==2u);
}
static void gps_str_push(char *out,unsigned cap,unsigned *pos,char c){
 if(*pos+1u<cap)out[(*pos)++]=c;
}
static void gps_str_append(char *out,unsigned cap,unsigned *pos,const char *s){
 while(*s)gps_str_push(out,cap,pos,*s++);
}
static void gps_str_u32(char *out,unsigned cap,unsigned *pos,uint32_t v,unsigned pad){
 char buf[12];unsigned n=0;
 do{buf[n++]=(char)('0'+(v%10u));v/=10u;}while(v);
 while(n<pad)buf[n++]='0';
 while(n)gps_str_push(out,cap,pos,buf[--n]);
}
static void gps_format_status(char *line1,unsigned cap1,char *line2,unsigned cap2,int *locked_out){
 unsigned p1=0,p2=0;
 if(GPS_STATUS==2u){
  const volatile uint32_t *rec=(const volatile uint32_t *)GPS_NATIVE_RECORD;
  uint32_t r[12];
  for(unsigned i=0;i<12u;i++)r[i]=rec[i];
  uint32_t lat_deg=r[6]&0xffu,lat_min=(r[6]>>8)&0xffu,lat_fhi=(r[6]>>16)&0xffu,lat_flo=(r[6]>>24)&0xffu;
  uint32_t lat_frac=(lat_min*10000u+lat_fhi*100u+lat_flo+30u)/60u;
  if(lat_frac>=10000u){lat_deg++;lat_frac-=10000u;}
  uint32_t lon_deg=r[8]&0xffu,lon_min=(r[8]>>8)&0xffu,lon_fhi=(r[8]>>16)&0xffu,lon_flo=(r[8]>>24)&0xffu;
  uint32_t lon_frac=(lon_min*10000u+lon_fhi*100u+lon_flo+30u)/60u;
  if(lon_frac>=10000u){lon_deg++;lon_frac-=10000u;}
  uint32_t alt_m=r[11];
  if(alt_m>99999u)alt_m=99999u;
  uint32_t hh=(r[3]>>24)&0xffu,mm=r[4]&0xffu,ss=(r[4]>>8)&0xffu;
  gps_str_append(line1,cap1,&p1,"GPS ");
  gps_str_u32(line1,cap1,&p1,lat_deg,0);
  gps_str_push(line1,cap1,&p1,'.');
  gps_str_u32(line1,cap1,&p1,lat_frac,4);
  gps_str_push(line1,cap1,&p1,r[5]?'S':'N');
  gps_str_push(line1,cap1,&p1,' ');
  gps_str_u32(line1,cap1,&p1,lon_deg,0);
  gps_str_push(line1,cap1,&p1,'.');
  gps_str_u32(line1,cap1,&p1,lon_frac,4);
  gps_str_push(line1,cap1,&p1,r[7]?'W':'E');

  gps_str_append(line2,cap2,&p2,"ALT ");
  if(r[10])gps_str_push(line2,cap2,&p2,'-');
  gps_str_u32(line2,cap2,&p2,alt_m,0);
  gps_str_append(line2,cap2,&p2,"M  ");
  gps_str_u32(line2,cap2,&p2,hh%24u,2);
  gps_str_push(line2,cap2,&p2,':');
  gps_str_u32(line2,cap2,&p2,mm%60u,2);
  gps_str_push(line2,cap2,&p2,':');
  gps_str_u32(line2,cap2,&p2,ss%60u,2);
  gps_str_push(line2,cap2,&p2,'Z');
  *locked_out=1;
 }else{
  gps_str_append(line1,cap1,&p1,HCI_STATE==4u?"GPS SEARCHING...":"GPS BT INIT...");
  *locked_out=0;
 }
 line1[p1<cap1?p1:cap1-1u]=0;
 line2[p2<cap2?p2:cap2-1u]=0;
}
static const uint8_t *gps_glyph(char c){
 static const struct{char ch;uint8_t rows[7];} tbl[]={
  {' ',{0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
  {'-',{0x00,0x00,0x00,0x1f,0x00,0x00,0x00}},
  {'.',{0x00,0x00,0x00,0x00,0x00,0x0c,0x0c}},
  {':',{0x00,0x0c,0x0c,0x00,0x0c,0x0c,0x00}},
  {'0',{0x0e,0x11,0x13,0x15,0x19,0x11,0x0e}},
  {'1',{0x04,0x0c,0x04,0x04,0x04,0x04,0x0e}},
  {'2',{0x0e,0x11,0x01,0x02,0x04,0x08,0x1f}},
  {'3',{0x1f,0x02,0x04,0x02,0x01,0x11,0x0e}},
  {'4',{0x02,0x06,0x0a,0x12,0x1f,0x02,0x02}},
  {'5',{0x1f,0x10,0x1e,0x01,0x01,0x11,0x0e}},
  {'6',{0x06,0x08,0x10,0x1e,0x11,0x11,0x0e}},
  {'7',{0x1f,0x01,0x02,0x04,0x08,0x08,0x08}},
  {'8',{0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}},
  {'9',{0x0e,0x11,0x11,0x0f,0x01,0x02,0x0c}},
  {'A',{0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}},
  {'B',{0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e}},
  {'C',{0x0e,0x11,0x10,0x10,0x10,0x11,0x0e}},
  {'D',{0x1c,0x12,0x11,0x11,0x11,0x12,0x1c}},
  {'E',{0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}},
  {'F',{0x1f,0x10,0x10,0x1e,0x10,0x10,0x10}},
  {'G',{0x0e,0x11,0x10,0x17,0x11,0x11,0x0f}},
  {'H',{0x11,0x11,0x11,0x1f,0x11,0x11,0x11}},
  {'I',{0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}},
  {'J',{0x07,0x02,0x02,0x02,0x02,0x12,0x0c}},
  {'K',{0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
  {'L',{0x10,0x10,0x10,0x10,0x10,0x10,0x1f}},
  {'M',{0x11,0x1b,0x15,0x15,0x11,0x11,0x11}},
  {'N',{0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
  {'O',{0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}},
  {'P',{0x1e,0x11,0x11,0x1e,0x10,0x10,0x10}},
  {'Q',{0x0e,0x11,0x11,0x11,0x15,0x12,0x0d}},
  {'R',{0x1e,0x11,0x11,0x1e,0x14,0x12,0x11}},
  {'S',{0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}},
  {'T',{0x1f,0x04,0x04,0x04,0x04,0x04,0x04}},
  {'U',{0x11,0x11,0x11,0x11,0x11,0x11,0x0e}},
  {'V',{0x11,0x11,0x11,0x11,0x11,0x0a,0x04}},
  {'W',{0x11,0x11,0x11,0x15,0x15,0x1b,0x11}},
  {'X',{0x11,0x11,0x0a,0x04,0x0a,0x11,0x11}},
  {'Y',{0x11,0x11,0x0a,0x04,0x04,0x04,0x04}},
  {'Z',{0x1f,0x01,0x02,0x04,0x08,0x10,0x1f}},
 };
 for(unsigned i=0;i<sizeof(tbl)/sizeof(tbl[0]);i++)
  if(tbl[i].ch==c)return tbl[i].rows;
 return tbl[0].rows;
}
static uint8_t nor_luma(const uint8_t *p){return (77u*p[0]+150u*p[1]+29u*p[2]+128u)>>8;}
static int overlay_slot0_info(uintptr_t unit,uint8_t **color_out,uint8_t **alpha_out,
                              uint32_t *w_out,uint32_t *h_out,uint32_t *cs_out,uint32_t *as_out){
 volatile const uint32_t *r=(volatile const uint32_t *)unit;
 uint32_t fmt=r[0x2200/4],roien=r[0x2640/4],ext=r[0x2400/4];
 uint32_t cs=r[0x2580/4]&0xffffu,as=r[0x25c0/4]&0xffffu;
 if((fmt&7u)!=6u||(roien&1u)==0u)return 0;
 uint32_t sw=ext&0xffffu,sh=(ext>>16)&0x3fffu;
 if(sw<320u||sw>2048u||sh<240u||sh>1440u||cs<sw*2u||as<sw)return 0;
 uint64_t cbus=((uint64_t)r[0x2444/4]<<32)|r[0x2440/4];
 uint64_t abus=((uint64_t)r[0x2504/4]<<32)|r[0x2500/4];
 if(cbus>=0xc00000000ULL)cbus-=0x400000000ULL;
 if(abus>=0xc00000000ULL)abus-=0x400000000ULL;
 if(cbus<0xa00000000ULL||cbus>=0xa80000000ULL||
    abus<0xa00000000ULL||abus>=0xa80000000ULL)return 0;
 *color_out=(uint8_t *)(uintptr_t)cbus;
 *alpha_out=(uint8_t *)(uintptr_t)abus;
 *w_out=sw;*h_out=sh;*cs_out=cs;*as_out=as;
 return 1;
}
static void overlay_composite_unit(uintptr_t unit){
 if(!STATE->nor_overlay||!STATE->nor_raster||!STATE->overlay_saved[4]||display_menu_open())return;
 uint8_t *cplane,*aplane;
 uint32_t sw,sh,cs,as;
 if(!overlay_slot0_info(unit,&cplane,&aplane,&sw,&sh,&cs,&as))return;
 STATE->probe[unit==0x15480000ULL][14]++;
 uint32_t bx0=STATE->overlay_saved[0],by0=STATE->overlay_saved[1];
 uint32_t bx1=STATE->overlay_saved[2],by1=STATE->overlay_saved[3];
 uint32_t ox=(sw>NOR_W?(sw-NOR_W)/2u:0u)&~1u,oy=40u;
 uint32_t y_end=by1;
 if(oy>=sh||ox>=sw)return;
 if(oy+y_end>sh)y_end=sh-oy;
 uint32_t x_end=bx1;
 if(ox+x_end>sw)x_end=(sw-ox)&~1u;
 if(bx0>=x_end||by0>=y_end)return;
 for(uint32_t y=by0;y<y_end;y++){
  const uint8_t *row=STATE->nor_raster+(size_t)y*NOR_W*4u;
  uint8_t *dc=cplane+(size_t)(oy+y)*cs+ox*2u;
  uint8_t *da=aplane+(size_t)(oy+y)*as+ox;
  for(uint32_t x=bx0;x+1u<x_end;x+=2u){
   const uint8_t *p0=row+x*4u,*p1=p0+4;
   uint8_t a0=p0[3],a1=p1[3];
   if(a0==0&&a1==0)continue;
   int r,g,b;
   uint8_t *c=dc+x*2u,*a=da+x;
   if(a0&&a1){
    r=(p0[0]+p1[0])/2;g=(p0[1]+p1[1])/2;b=(p0[2]+p1[2])/2;
    c[0]=nor_luma(p0);c[1]=nor_luma(p1);a[0]=a0;a[1]=a1;
   }else if(a0){
    r=p0[0];g=p0[1];b=p0[2];c[0]=nor_luma(p0);a[0]=a0;
   }else{
    r=p1[0];g=p1[1];b=p1[2];c[1]=nor_luma(p1);a[1]=a1;
   }
   c[2]=(uint8_t)((32768-43*r-85*g+128*b)>>8);
   c[3]=(uint8_t)((32768+128*r-107*g-21*b)>>8);
  }
  ptp_clean_dma(dc+bx0*2u,(x_end-bx0)*2u);
  ptp_clean_dma(da+bx0,x_end-bx0);
 }
}
static void overlay_erase_unit(uintptr_t unit){
 if(!STATE->overlay_saved[4])return;
 uint8_t *cplane,*aplane;
 uint32_t sw,sh,cs,as;
 if(!overlay_slot0_info(unit,&cplane,&aplane,&sw,&sh,&cs,&as))return;
 uint32_t bx0=STATE->overlay_saved[0],by0=STATE->overlay_saved[1];
 uint32_t bx1=STATE->overlay_saved[2],by1=STATE->overlay_saved[3];
 uint32_t ox=(sw>NOR_W?(sw-NOR_W)/2u:0u)&~1u,oy=40u;
 if(oy>=sh||ox>=sw)return;
 uint32_t y_end=(oy+by1>sh)?(sh-oy):by1;
 uint32_t x_end=(ox+bx1>sw)?(sw-ox):bx1;
 if(bx0>=x_end||by0>=y_end)return;
 for(uint32_t y=by0;y<y_end;y++){
  uint8_t *da=aplane+(size_t)(oy+y)*as+ox+bx0;
  memset(da,0,x_end-bx0);
  ptp_clean_dma(da,x_end-bx0);
 }
}
static void gps_imenu_erase_unit(uintptr_t unit){
 unsigned idx=(unit==0x15480000ULL);
 uint32_t bx0=STATE->gps_imenu_box[idx][0],by0=STATE->gps_imenu_box[idx][1];
 uint32_t bx1=STATE->gps_imenu_box[idx][2],by1=STATE->gps_imenu_box[idx][3];
 if(bx1<=bx0||by1<=by0)return;
 uint8_t *cplane,*aplane;
 uint32_t sw,sh,cs,as;
 if(overlay_slot0_info(unit,&cplane,&aplane,&sw,&sh,&cs,&as)){
  if(by1>sh)by1=sh;
  if(bx1>sw)bx1=sw;
  if(bx0<bx1&&by0<by1){
   for(uint32_t y=by0;y<by1;y++){
    uint8_t *da=aplane+(size_t)y*as+bx0;
    memset(da,0,bx1-bx0);
    ptp_clean_dma(da,bx1-bx0);
   }
  }
 }
 STATE->gps_imenu_box[idx][0]=0;
 STATE->gps_imenu_box[idx][1]=0;
 STATE->gps_imenu_box[idx][2]=0;
 STATE->gps_imenu_box[idx][3]=0;
}
static void gps_imenu_fill_line(uint8_t *row,uint32_t bar_w,uint32_t text_x,uint32_t adv,
                                uint32_t s,uint32_t gy,const char *text,unsigned len){
 uint32_t glyph_w=s*5u;
 for(unsigned ci=0;ci<len;ci++){
  uint32_t tx=text_x+ci*adv;
  if(tx+glyph_w+2u>=bar_w)break;
  uint8_t bits=gps_glyph(text[ci])[gy];
  for(uint32_t gx=0;gx<5u;gx++){
   if((bits>>(4u-gx))&1u){
    uint32_t px=tx+gx*s;
    for(uint32_t k=0;k<s;k++)row[px+k]=2u;
   }
  }
 }
}
static void gps_imenu_draw_unit(uintptr_t unit){
 uint8_t *cplane,*aplane;
 uint32_t sw,sh,cs,as;
 if(!overlay_slot0_info(unit,&cplane,&aplane,&sw,&sh,&cs,&as))return;
 if(sw<320u||sh<240u)return;
 char line1[32],line2[32];
 int locked=0;
 gps_format_status(line1,sizeof(line1),line2,sizeof(line2),&locked);
 unsigned len1=0,len2=0;
 while(line1[len1])len1++;
 while(line2[len2])len2++;
 unsigned max_len=len1>len2?len1:len2;
 uint32_t s=sw>=640u?4u:3u;
 uint32_t glyph_h=s*7u,adv=s*6u;
 uint32_t pad_x=s*3u,pad_y=s*3u,dot_sz=s*3u,line_gap=s*3u;
 uint32_t text_x=pad_x+dot_sz+s*2u;
 uint32_t max_w=sw>24u?((sw-24u)&~1u):(sw&~1u);
 if(max_w>1000u)max_w=1000u;
 uint32_t bar_w=(text_x+max_len*adv+pad_x+1u)&~1u;
 if(bar_w>max_w)bar_w=max_w;
 uint32_t bar_h=len2?(pad_y+glyph_h+line_gap+glyph_h+pad_y):(pad_y+glyph_h+pad_y);
 uint32_t bx0=((sw-bar_w)/2u)&~1u,by0=20u;
 if(by0+bar_h>sh)return;
 uint32_t bx1=bx0+bar_w,by1=by0+bar_h;
 unsigned idx=(unit==0x15480000ULL);
 if(STATE->gps_imenu_box[idx][2]>STATE->gps_imenu_box[idx][0]&&
    (STATE->gps_imenu_box[idx][0]!=bx0||STATE->gps_imenu_box[idx][1]!=by0||
     STATE->gps_imenu_box[idx][2]!=bx1||STATE->gps_imenu_box[idx][3]!=by1)){
  gps_imenu_erase_unit(unit);
 }
 uint8_t pal[4][4]={
  {16,20,26,210},
  {96,108,124,235},
  {255,255,255,255},
  {locked?46u:245u,locked?213u:166u,locked?115u:35u,255}
 };
 uint32_t dy0=pad_y+(glyph_h-dot_sz)/2u,dy1=dy0+dot_sz;
 uint32_t y1_start=pad_y,y2_start=pad_y+glyph_h+line_gap;
 uint8_t *row=STATE->gps_imenu_row;
 for(uint32_t y=0;y<bar_h;y++){
  uint8_t base=(y<2u||y+2u>=bar_h)?1u:0u;
  for(uint32_t x=0;x<bar_w;x++)row[x]=(x<2u||x+2u>=bar_w)?1u:base;
  if(y>=dy0&&y<dy1){
   uint32_t trim=(y<dy0+2u||y+2u>=dy1)?2u:0u;
   uint32_t dx0=pad_x+trim,dx1=pad_x+dot_sz-trim;
   for(uint32_t x=dx0;x<dx1&&x+2u<bar_w;x++)row[x]=3u;
  }
  if(y>=y1_start&&y<y1_start+glyph_h)
   gps_imenu_fill_line(row,bar_w,text_x,adv,s,(y-y1_start)/s,line1,len1);
  else if(len2&&y>=y2_start&&y<y2_start+glyph_h)
   gps_imenu_fill_line(row,bar_w,text_x,adv,s,(y-y2_start)/s,line2,len2);
  uint8_t *dc=cplane+(size_t)(by0+y)*cs+bx0*2u;
  uint8_t *da=aplane+(size_t)(by0+y)*as+bx0;
  for(uint32_t x=0;x+1u<bar_w;x+=2u){
   const uint8_t *p0=pal[row[x]],*p1=pal[row[x+1u]];
   int r=(p0[0]+p1[0])/2,g=(p0[1]+p1[1])/2,b=(p0[2]+p1[2])/2;
   uint8_t *c=dc+x*2u,*a=da+x;
   c[0]=nor_luma(p0);
   c[1]=nor_luma(p1);
   c[2]=(uint8_t)((32768-43*r-85*g+128*b)>>8);
   c[3]=(uint8_t)((32768+128*r-107*g-21*b)>>8);
   a[0]=p0[3];
   a[1]=p1[3];
  }
  ptp_clean_dma(dc,bar_w*2u);
  ptp_clean_dma(da,bar_w);
 }
 STATE->gps_imenu_box[idx][0]=bx0;
 STATE->gps_imenu_box[idx][1]=by0;
 STATE->gps_imenu_box[idx][2]=bx1;
 STATE->gps_imenu_box[idx][3]=by1;
}
static void overlay_service_unit(uintptr_t unit){
 int show=gps_imenu_should_show();
 if(!__atomic_load_n(&STATE->overlay_liveview,__ATOMIC_ACQUIRE)&&
    !__atomic_load_n(&STATE->overlay_clear_pending,__ATOMIC_ACQUIRE)&&
    !show&&!__atomic_load_n(&STATE->gps_imenu_active,__ATOMIC_ACQUIRE))return;
 if(__atomic_test_and_set(&STATE->overlay_lock,__ATOMIC_ACQUIRE))return;
 if(__atomic_exchange_n(&STATE->overlay_clear_pending,0,__ATOMIC_ACQ_REL)){
  overlay_erase_unit(0x15484000ULL);
  overlay_erase_unit(0x15480000ULL);
  STATE->nor_overlay=0;
  STATE->overlay_saved[4]=0;
 }
 if(__atomic_load_n(&STATE->overlay_liveview,__ATOMIC_ACQUIRE))overlay_composite_unit(unit);
 if(show){
  gps_imenu_draw_unit(unit);
  __atomic_store_n(&STATE->gps_imenu_active,1,__ATOMIC_RELEASE);
 }else if(__atomic_load_n(&STATE->gps_imenu_active,__ATOMIC_ACQUIRE)){
  gps_imenu_erase_unit(unit);
  if(!STATE->gps_imenu_box[0][2]&&!STATE->gps_imenu_box[1][2])
   __atomic_store_n(&STATE->gps_imenu_active,0,__ATOMIC_RELEASE);
 }
 __atomic_clear(&STATE->overlay_lock,__ATOMIC_RELEASE);
}
static void overlay_service(void){
 int show=gps_imenu_should_show();
 if(!__atomic_load_n(&STATE->overlay_liveview,__ATOMIC_ACQUIRE)&&
    !__atomic_load_n(&STATE->overlay_clear_pending,__ATOMIC_ACQUIRE)&&
    !show&&!__atomic_load_n(&STATE->gps_imenu_active,__ATOMIC_ACQUIRE))return;
 if(__atomic_test_and_set(&STATE->overlay_lock,__ATOMIC_ACQUIRE))return;
 if(__atomic_exchange_n(&STATE->overlay_clear_pending,0,__ATOMIC_ACQ_REL)){
  overlay_erase_unit(0x15484000ULL);
  overlay_erase_unit(0x15480000ULL);
  STATE->nor_overlay=0;
  STATE->overlay_saved[4]=0;
 }
 if(__atomic_load_n(&STATE->overlay_liveview,__ATOMIC_ACQUIRE)){
  overlay_composite_unit(0x15484000ULL);
  overlay_composite_unit(0x15480000ULL);
 }
 if(show){
  uint64_t now=ble_uptime_ms();
  if(!__atomic_load_n(&STATE->gps_imenu_active,__ATOMIC_ACQUIRE)||now>=STATE->gps_imenu_next_ms){
   gps_imenu_draw_unit(0x15484000ULL);
   gps_imenu_draw_unit(0x15480000ULL);
   STATE->gps_imenu_next_ms=now+250u;
   __atomic_store_n(&STATE->gps_imenu_active,1,__ATOMIC_RELEASE);
  }
 }else if(__atomic_load_n(&STATE->gps_imenu_active,__ATOMIC_ACQUIRE)){
  gps_imenu_erase_unit(0x15484000ULL);
  gps_imenu_erase_unit(0x15480000ULL);
  __atomic_store_n(&STATE->gps_imenu_active,0,__ATOMIC_RELEASE);
 }
 __atomic_clear(&STATE->overlay_lock,__ATOMIC_RELEASE);
}
static z63_status_t overlay_clear(void){
 __atomic_store_n(&STATE->overlay_liveview,0,__ATOMIC_RELEASE);
 __atomic_store_n(&STATE->overlay_clear_pending,1,__ATOMIC_RELEASE);
 overlay_service();
 return Z63_OK;
}

extern uint32_t native_layer_request(void *device,uint32_t request) __attribute__((visibility("hidden")));
static uint32_t display_layer_request(void *device,uint32_t request){
 uintptr_t unit=*(const uintptr_t *)((const uint8_t *)device+8);
 if(unit==0x15484000ULL||unit==0x15480000ULL){STATE->probe[unit==0x15480000ULL][15]++; overlay_service_unit(unit);}
 return native_layer_request(device,request);
}
static int overlay_install(void){
 const uintptr_t site=0x402b39c4ULL;
 uint32_t branch=0x14000000u|((((uintptr_t)display_layer_request-site)/4)&0x3ffffff);
 uint32_t old=*(const uint32_t *)site;
 if(old==branch)return 1;
 /* Check the stock entry and LCD layer-request store on each profile. */
 if(old!=0xf9400408u||*(const uint32_t *)(site+0x3c)!=0xb9268509u)return 0;
 *(uint32_t *)(site+DELTA)=branch;
 z63_c201_cache_sync_exec((void *)(site+DELTA),4);
 return 1;
}
static z63_status_t nor_fb(z63_fb_info_t *fb){
 if(!fb)return overlay_clear();
 if(!STATE->action_busy)return Z63_ERR_DENIED;
 if(!STATE->nor_raster){
  uint8_t *p=ALLOC(4*NOR_PIXELS+63,0);if(!p)return Z63_ERR_NOMEM;
  STATE->nor_raster=(void *)(((uintptr_t)p+63)&~63ULL);
  memset(STATE->nor_raster,0,4*NOR_PIXELS);
 }
 *fb=(z63_fb_info_t){STATE->nor_raster,NOR_W,NOR_H,NOR_W*4,Z63_PIXFMT_RGBA8888};
 return Z63_OK;
}
static z63_status_t nor_present(void){
 if(!STATE->nor_raster||!STATE->action_busy)return Z63_ERR_DENIED;
 if((NOR_REG(0x2200)&7)!=6&&((*(volatile uint32_t *)0x15482200ULL)&7)!=6)return Z63_ERR_UNSUPPORTED;
 uint32_t bx0=NOR_W,by0=NOR_H,bx1=0,by1=0;
 const uint8_t *p=STATE->nor_raster;
 for(uint32_t y=0;y<NOR_H;y++){
  for(uint32_t x=0;x<NOR_W;x++,p+=4){
   if(p[3]){
    if(x<bx0)bx0=x;
    if(x+1u>bx1)bx1=x+1u;
    if(y<by0)by0=y;
    if(y+1u>by1)by1=y+1u;
   }
  }
 }
 if(__atomic_test_and_set(&STATE->overlay_lock,__ATOMIC_ACQUIRE))return Z63_ERR_BUSY;
 if(__atomic_exchange_n(&STATE->overlay_clear_pending,0,__ATOMIC_ACQ_REL)){
  overlay_erase_unit(0x15484000ULL);
  overlay_erase_unit(0x15480000ULL);
  STATE->nor_overlay=0;
  STATE->overlay_saved[4]=0;
 }
 if(bx0<bx1&&by0<by1){
  STATE->overlay_saved[0]=bx0&~1u;
  STATE->overlay_saved[1]=by0;
  STATE->overlay_saved[2]=(bx1+1u)&~1u;
  if(STATE->overlay_saved[2]>NOR_W)STATE->overlay_saved[2]=NOR_W;
  STATE->overlay_saved[3]=by1;
  STATE->overlay_saved[4]=1u;
  STATE->nor_overlay=1u;
  __atomic_store_n(&STATE->overlay_liveview,STATE->periodic_running,__ATOMIC_RELEASE);
  overlay_composite_unit(0x15484000ULL);
  overlay_composite_unit(0x15480000ULL);
 }else{
  STATE->nor_overlay=0;
  STATE->overlay_saved[4]=0;
  __atomic_store_n(&STATE->overlay_liveview,0,__ATOMIC_RELEASE);
 }
 __atomic_clear(&STATE->overlay_lock,__ATOMIC_RELEASE);
 return Z63_OK;
}
