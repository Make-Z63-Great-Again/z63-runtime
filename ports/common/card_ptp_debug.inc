/* Route A PTP diagnostics. All persistent buffers are service-heap allocations. */
#ifndef Z63_PTP_VALIDATE
#error firmware PTP addresses must be supplied by the profile
#endif
#define PTP_RING_BYTES 8192u
#define PTP_TX_BYTES 4096u
#define PTP_RANGE_MIN 0x9630u
#define PTP_RANGE_MAX 0x9637u
#define PTP_BOARD ((volatile uint8_t *)0xa165f0000ULL)
#include "card_ptp_ring.h"
#define ptp_ring ((z63_ptp_log_entry_t *)STATE->ptp.ring)
#define ptp_tx ((uint8_t *)STATE->ptp.tx)
#define ptp_seq (STATE->ptp.seq)
#define ptp_forward_log (STATE->ptp.forward_log)
#define ptp_min (STATE->ptp.op_min)
#define ptp_max (STATE->ptp.op_max)
#define ptp_handler (STATE->ptp.handler)
#define ptp_context (STATE->ptp.context)
#define ptp_owner_start (STATE->ptp.owner_start)
#define ptp_owner_size (STATE->ptp.owner_size)
#define ptp_saved_validate (STATE->ptp.saved_validate)
#define ptp_saved_execute (STATE->ptp.saved_execute)
#define ptp_saved_validate2 (STATE->ptp.saved_validate2)
#define ptp_saved_execute2 (STATE->ptp.saved_execute2)
#define ptp_hooks_live (STATE->ptp.hooks_live)
#define ptp_push_fd (STATE->ptp.push_fd)
#define ptp_push_total (STATE->ptp.push_total)
#define ptp_push_written (STATE->ptp.push_written)
#define ptp_push_used (STATE->ptp.push_used)
#define ptp_push_crc (STATE->ptp.push_crc)
#define ptp_push_buf (STATE->ptp.push_buf)
#define ptp_push_path (STATE->ptp.push_path)
static void ptp_copy_text(char *out,const char *in,unsigned cap){unsigned i=0;if(in)while(i+1<cap&&in[i]){out[i]=in[i];i++;}out[i]=0;}
static z63_status_t ptp_log(uint32_t level,const char *tag,const char *msg){
 if(ptp_ring){uint32_t seq=__atomic_fetch_add(&ptp_seq,1,__ATOMIC_RELAXED);z63_ptp_log_entry_t *e=&ptp_ring[seq% (PTP_RING_BYTES/sizeof(*ptp_ring))];e->seq=seq;e->level=level;for(unsigned z=0;z<sizeof(e->text);z++)e->text[z]=0;ptp_copy_text(e->text,tag,20);unsigned n=0;while(n<19&&e->text[n])n++;if(n<55)e->text[n++]=':';if(msg)for(unsigned i=0;n<56&&msg[i];i++)e->text[n++]=msg[i];if(n<56)e->text[n]=0;}
 return ptp_forward_log?ptp_forward_log(level,tag,msg):Z63_ERR_DENIED;
}
static z63_status_t ptp_read_log(uint32_t *cursor,void *out,uint32_t cap,uint32_t *written){
 if(!cursor||!written||(!out&&cap)||!ptp_ring)return Z63_ERR_INVALID;uint32_t latest=__atomic_load_n(&ptp_seq,__ATOMIC_ACQUIRE);*written=z63_ptp_ring_read(ptp_ring,PTP_RING_BYTES/sizeof(*ptp_ring),latest,cursor,out,cap);return Z63_OK;
}
static z63_status_t ptp_board(z63_ptp_board_status_t *o){if(!o)return Z63_ERR_INVALID;memset(o,0,sizeof(*o));volatile uint8_t *b=PTP_BOARD;o->magic=*(volatile uint64_t *)(b+0);o->boot_rc=*(volatile int32_t *)(b+8);o->maps=*(volatile uint32_t *)(b+12);o->ttbr=*(volatile uint64_t *)(b+24);o->loader_pte=*(volatile uint64_t *)(b+32);o->drive=b[392];o->short_names=b[393];o->boot_state=*(volatile uint32_t *)(b+396);o->executions=STATE->executions;for(unsigned i=0;i<30;i++)o->entry_rc[i]=STATE->entry_rc[i];return Z63_OK;}
static z63_status_t ptp_mem(uint64_t addr,void *out,uint32_t len){if(!out||!len||len>4096)return Z63_ERR_INVALID;uint64_t end=addr+len;if(end<addr)return Z63_ERR_DENIED;if(!((addr>=0x40000000ULL&&end<=0x48000000ULL)||(addr>=0xa00000000ULL&&end<=0xa40000000ULL)))return Z63_ERR_DENIED;uint8_t *d=out;while(addr<end){uint64_t page=addr&~0xfffULL,par;__asm__ volatile("at s1e1r, %1\nisb\nmrs %0, par_el1" : "=r"(par) : "r"(addr) : "memory");if(par&1u)return Z63_ERR_DENIED;unsigned attr=(unsigned)((par>>56)&0xffu);if(attr==0||attr==4||attr==8||attr==12)return Z63_ERR_DENIED;uint32_t n=(uint32_t)(0x1000-(addr-page));if(n>end-addr)n=(uint32_t)(end-addr);volatile const uint8_t *s=(volatile const uint8_t *)(uintptr_t)addr;while(n--)*d++=*s++,addr++;}return Z63_OK;}
static z63_status_t ptp_register_handler(uint16_t,uint16_t,z63_ptp_handler_fn,void *);
static void ptp_push_abort(void);

static void ptp_sync_insn(uintptr_t alias,uintptr_t exec){
#if defined(__aarch64__) && !defined(__APPLE__)
 /* Clean D-cache on the RW-NX alias VA and invalidate I-cache on the executed RX VA. */
 __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %1\n dsb ish\n isb"::"r"(alias),"r"(exec):"memory");
#else
 (void)alias;(void)exec;
#endif
}
static int ptp_branch_fits(uintptr_t pc,uintptr_t target){int64_t d=(int64_t)target-(int64_t)pc;return (d&3)==0&&d>=-(1LL<<27)&&d<(1LL<<27);}
static uint32_t ptp_branch(uintptr_t pc,uintptr_t target){int64_t d=(int64_t)target-(int64_t)pc;return 0x94000000u|((uint32_t)(d>>2)&0x03ffffffu);}
static int ptp_rx_callback(z63_ptp_handler_fn fn){uintptr_t p=(uintptr_t)fn;return fn&&ptp_owner_size&&p>=ptp_owner_start&&(p-ptp_owner_start)<ptp_owner_size;}
static int ptp_validate_hook(void *cmd){uint32_t op=*(volatile uint16_t *)((uint8_t *)cmd+6);if(z63_ptp_route_claims((uint16_t)op,ptp_min,ptp_max,__atomic_load_n(&ptp_handler,__ATOMIC_ACQUIRE)!=NULL))return 1;return ((int (*)(void *))(uintptr_t)Z63_PTP_VALIDATE_ORIG)(cmd);}
static void ptp_execute_hook(void *cmd){uint32_t op=*(volatile uint16_t *)((uint8_t *)cmd+6);z63_ptp_handler_fn handler=__atomic_load_n(&ptp_handler,__ATOMIC_ACQUIRE);if(!z63_ptp_route_claims((uint16_t)op,ptp_min,ptp_max,handler!=NULL)){((void (*)(void *))(uintptr_t)Z63_PTP_EXECUTE_ORIG)(cmd);return;}z63_ptp_req_t q;z63_ptp_resp_t r;memset(&q,0,sizeof(q));memset(&r,0,sizeof(r));q.opcode=(uint16_t)op;uint32_t raw_len=*(uint32_t *)cmd;q.param_count=raw_len>=12?(uint16_t)((raw_len-12)/4):0;if(q.param_count>5)q.param_count=5;q.transaction_id=*(uint32_t *)((uint8_t *)cmd+8);memcpy(q.params,(uint8_t *)cmd+12,sizeof(q.params));r.resp_code=0x2001;r.data_buf=ptp_tx;r.data_cap=4096;z63_status_t st=handler(&q,&r,ptp_context);if(st!=Z63_OK&&r.resp_code==0x2001)r.resp_code=st==Z63_ERR_DENIED?0x200f:0x201d;if(r.resp_param_count>5)r.resp_param_count=5;if(r.data_len>4096)r.resp_code=0x201d;else if(r.data_len){int ok=((uint32_t (*)(void *,void *,uint32_t,uint32_t))(uintptr_t)Z63_PTP_DATA_IN)(cmd,r.data_buf,r.data_len,0xffffffffu);if(!(ok&1u))r.resp_code=0x2007;}((void (*)(void *,uint32_t,uint32_t,uint32_t *,uint32_t))(uintptr_t)Z63_PTP_RESPONSE)(cmd,r.resp_code,r.resp_param_count,r.resp_param_count?r.resp_params:NULL,0);}
static uint32_t *ptp_saved_slot(unsigned idx){
 switch(idx){
 case 0:return &ptp_saved_validate;
 case 1:return &ptp_saved_execute;
 case 2:return &ptp_saved_validate2;
 default:return &ptp_saved_execute2;
 }
}
static z63_status_t ptp_register_handler(uint16_t lo,uint16_t hi,z63_ptp_handler_fn fn,void *ctx){
 static const struct {uint64_t pc;uint32_t expected;uint8_t is_exec;} sites[4]={
  {Z63_PTP_VALIDATE,0x940003b2u,0},
  {Z63_PTP_EXECUTE,0x940003deu,1},
  {Z63_PTP_VALIDATE2,0x9400036eu,0},
  {Z63_PTP_EXECUTE2,0x9400039au,1},
 };
 if(!fn){
  __atomic_store_n(&ptp_handler,NULL,__ATOMIC_RELEASE);ptp_context=NULL;ptp_min=ptp_max=0;ptp_push_abort();
  if(ptp_hooks_live){
   for(unsigned i=0;i<4;i++){uintptr_t pc=(uintptr_t)sites[i].pc;*(volatile uint32_t *)(pc+DELTA)=*ptp_saved_slot(i);ptp_sync_insn(pc+DELTA,pc);}
   ptp_hooks_live=0;
  }
  return Z63_OK;
 }
 if(lo>hi||lo<PTP_RANGE_MIN||hi>PTP_RANGE_MAX||!ptp_rx_callback(fn)||!ptp_tx)return Z63_ERR_DENIED;
 if(!ptp_hooks_live){
  for(unsigned i=0;i<4;i++){
   uintptr_t pc=(uintptr_t)sites[i].pc;
   uintptr_t hook=sites[i].is_exec?(uintptr_t)ptp_execute_hook:(uintptr_t)ptp_validate_hook;
   uint32_t *saved=ptp_saved_slot(i);
   *saved=*(volatile uint32_t *)(pc+DELTA);
   if(*saved!=sites[i].expected){
    if(!ptp_branch_fits(pc,hook)||*saved!=ptp_branch(pc,hook))return Z63_ERR_MISMATCH;
    *saved=sites[i].expected;
   }
   if(!ptp_branch_fits(pc,hook))return Z63_ERR_UNSUPPORTED;
  }
  for(unsigned i=0;i<4;i++){
   uintptr_t pc=(uintptr_t)sites[i].pc;
   uintptr_t hook=sites[i].is_exec?(uintptr_t)ptp_execute_hook:(uintptr_t)ptp_validate_hook;
   *(volatile uint32_t *)(pc+DELTA)=ptp_branch(pc,hook);
   ptp_sync_insn(pc+DELTA,pc);
  }
  ptp_hooks_live=1;
 }
 ptp_min=lo;ptp_max=hi;ptp_context=ctx;__atomic_store_n(&ptp_handler,fn,__ATOMIC_RELEASE);return Z63_OK;
}
static void ptp_clean_dma(const void *addr,uint32_t size){
#if defined(__aarch64__) && !defined(__APPLE__)
 uintptr_t a=(uintptr_t)addr&~(uintptr_t)63,end=(uintptr_t)addr+size;
 for(;a<end;a+=64u)__asm__ volatile("dc cvac, %0"::"r"(a):"memory");
 __asm__ volatile("dsb ish":::"memory");
#else
 (void)addr;(void)size;
#endif
}
static uint32_t ptp_crc32_step(uint32_t crc,uint8_t byte){
 crc^=byte;
 for(unsigned b=0;b<8u;b++)crc=(crc&1u)?((crc>>1)^0xedb88320u):(crc>>1);
 return crc;
}
static int ptp_str_eq(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static int ptp_ends_with(const char *s,unsigned len,const char *suf,unsigned slen){
 if(len<=slen)return 0;
 for(unsigned i=0;i<slen;i++)if(s[len-slen+i]!=suf[i])return 0;
 return 1;
}
static int ptp_starts_with(const char *s,unsigned len,const char *pre,unsigned plen){
 if(len<=plen)return 0;
 for(unsigned i=0;i<plen;i++)if(s[i]!=pre[i])return 0;
 return 1;
}
static int ptp_push_path_ok(const char *p){
 if(!p||!p[0]||p[0]=='/')return 0;
 unsigned len=0;
 for(;len<64u&&p[len];len++){
  char c=p[len];
  int ok=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'||c=='/';
  if(!ok)return 0;
  if(c=='.'&&p[len+1]=='.')return 0;
 }
 if(len==0||len>60u||p[len]!=0)return 0;
 if(ptp_str_eq(p,"autoload.txt")||ptp_str_eq(p,"BOOT.BIN"))return 1;
 const char *sub=NULL;const char *ext=NULL;unsigned elen=0;
 if(ptp_starts_with(p,len,"ports/",6u)){sub=p+6;ext=".port";elen=5u;}
 else if(ptp_starts_with(p,len,"modules/",8u)){sub=p+8;ext=".zmod";elen=5u;}
 else if(ptp_starts_with(p,len,"data/shutter_sound/",19u)){sub=p+19;ext=".wav";elen=4u;}
 else if(ptp_starts_with(p,len,"data/font/",10u)){sub=p+10;ext=".hif";elen=4u;}
 else if(ptp_starts_with(p,len,"data/ble_hub/",13u)){sub=p+13;ext=".ini";elen=4u;}
 else return 0;
 unsigned slen=0;
 for(;sub[slen];slen++)if(sub[slen]=='/')return 0;
 if(ptp_str_eq(sub,".")||ptp_str_eq(sub,".."))return 0;
 return ptp_ends_with(sub,slen,ext,elen);
}
static int32_t ptp_push_open_native(const char *rel){
 char drv=(char)PTP_BOARD[392];
 if(drv!='A'&&drv!='B')drv='B';
 char native[128];unsigned pos=0;
 native[pos++]=drv;native[pos++]=':';native[pos++]='\\';
 const char *rt="NikonRuntime\\";
 for(unsigned i=0;rt[i];i++)native[pos++]=rt[i];
 for(unsigned i=0;rel[i]&&pos<sizeof(native)-1u;i++)native[pos++]=rel[i]=='/'?'\\':rel[i];
 native[pos]=0;
 int32_t fd=OPEN(native,0x301,0);
  if(fd<0){
   char dir[128];unsigned d=0;
   dir[d++]=drv;dir[d++]=':';dir[d++]='\\';
   const char *r="NikonRuntime";
   for(unsigned i=0;r[i];i++)dir[d++]=r[i];
   dir[d]=0;(void)MKDIR(dir);
   dir[d++]='\\';
   for(unsigned i=0;rel[i]&&d<sizeof(dir)-2u;i++){
    if(rel[i]=='/'){dir[d]=0;(void)MKDIR(dir);dir[d++]='\\';}
    else dir[d++]=rel[i];
   }
   fd=OPEN(native,0x301,0);
  }
 return fd;
}
static void ptp_push_abort(void){
 if(ptp_push_fd>=0){(void)CLOSE(ptp_push_fd);ptp_push_fd=-1;}
 ptp_push_total=0;ptp_push_written=0;ptp_push_used=0;ptp_push_crc=0xffffffffu;
}
static int ptp_push_flush(void){
 if(!ptp_push_used)return 1;
 ptp_clean_dma(ptp_push_buf,ptp_push_used);
 uint32_t got=0;
 int rc=WRITE(ptp_push_fd,ptp_push_buf,ptp_push_used,&got);
 uint32_t expect=ptp_push_used;ptp_push_used=0;
 return rc==0&&got==expect;
}
static z63_status_t ptp_card_push(const z63_ptp_req_t *q,z63_ptp_resp_t *r){
 if(!q||!r)return Z63_ERR_INVALID;
 switch(q->opcode){
 case 0x9635u:{
  if(q->param_count<3u){r->resp_code=0x201du;return Z63_OK;}
  uint32_t total=q->params[0],flags=q->params[1],idx=flags&0x7fffffffu;
  int is_last=(flags&0x80000000u)!=0;
  if(!total||total>2097152u||idx>4u){ptp_push_abort();r->resp_code=0x201du;return Z63_OK;}
  if(idx==0u){ptp_push_abort();memset(ptp_push_path,0,sizeof(ptp_push_path));ptp_push_total=total;}
  else if(ptp_push_total!=total){ptp_push_abort();r->resp_code=0x201du;return Z63_OK;}
  unsigned base=idx*12u;
  for(unsigned w=0;w<3u;w++){
   uint32_t v=(2u+w<q->param_count)?q->params[2u+w]:0u;
   for(unsigned b=0;b<4u;b++)ptp_push_path[base+w*4u+b]=(char)((v>>(8u*b))&0xffu);
  }
  if(is_last){
   ptp_push_path[sizeof(ptp_push_path)-1u]=0;
   if(!ptp_push_path_ok(ptp_push_path)){ptp_push_total=0;r->resp_code=0x200fu;return Z63_OK;}
   if(!ptp_push_buf)ptp_push_buf=(uint8_t *)service_alloc(4096u,512u);
   if(!ptp_push_buf){ptp_push_total=0;r->resp_code=0x201du;return Z63_OK;}
   int32_t fd=ptp_push_open_native(ptp_push_path);
   if(fd<0){ptp_push_total=0;r->resp_code=0x2007u;return Z63_OK;}
   ptp_push_fd=fd;ptp_push_written=0;ptp_push_used=0;ptp_push_crc=0xffffffffu;
  }
  r->resp_code=0x2001u;return Z63_OK;
 }
 case 0x9636u:{
  if(q->param_count<2u){r->resp_code=0x201du;return Z63_OK;}
  uint32_t meta=q->params[0],len=meta&0xffu,off24=meta>>8;
  if(ptp_push_fd<0||!ptp_push_buf||len<1u||len>16u||q->param_count<1u+((len+3u)/4u)||
     (ptp_push_written&0x00ffffffu)!=off24||len>ptp_push_total-ptp_push_written){
   r->resp_code=0x201du;return Z63_OK;
  }
  for(unsigned i=0;i<len;i++){
   uint8_t byte=(uint8_t)((q->params[1u+(i/4u)]>>(8u*(i&3u)))&0xffu);
   ptp_push_buf[ptp_push_used++]=byte;
   ptp_push_crc=ptp_crc32_step(ptp_push_crc,byte);
   ptp_push_written++;
   if(ptp_push_used==4096u&&!ptp_push_flush()){ptp_push_abort();r->resp_code=0x2007u;return Z63_OK;}
  }
  r->resp_code=0x2001u;r->resp_param_count=1u;r->resp_params[0]=ptp_push_written;return Z63_OK;
 }
 case 0x9637u:{
  if(q->param_count<2u){r->resp_code=0x201du;return Z63_OK;}
  uint32_t exp_total=q->params[0],exp_crc=q->params[1];
  if(exp_total==0u&&exp_crc==0u){ptp_push_abort();r->resp_code=0x2001u;return Z63_OK;}
  if(ptp_push_fd<0){r->resp_code=0x201du;return Z63_OK;}
  int io_ok=ptp_push_flush();
  if(CLOSE(ptp_push_fd)!=0)io_ok=0;
  ptp_push_fd=-1;ptp_push_used=0;
  uint32_t crc=ptp_push_crc^0xffffffffu;
  r->resp_param_count=2u;r->resp_params[0]=ptp_push_written;r->resp_params[1]=crc;
  ptp_push_total=0;
  r->resp_code=!io_ok?0x2007u:(ptp_push_written!=exp_total||crc!=exp_crc)?0x201du:0x2001u;
  return Z63_OK;
 }
 default:r->resp_code=0x201du;return Z63_OK;
 }
}
static void ptp_debug_init(z63_status_t (*forward)(uint32_t,const char *,const char *)){STATE->ptp.push_fd=-1;STATE->ptp.ops.register_handler=ptp_register_handler;STATE->ptp.ops.read_log_ring=ptp_read_log;STATE->ptp.ops.read_board_status=ptp_board;STATE->ptp.ops.read_mem_checked=ptp_mem;STATE->ptp.ops.card_push=ptp_card_push;ptp_forward_log=forward;if(!ptp_ring)STATE->ptp.ring=service_alloc(PTP_RING_BYTES,64);if(!ptp_tx)STATE->ptp.tx=service_alloc(PTP_TX_BYTES,64);}
