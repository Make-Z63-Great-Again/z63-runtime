#include "target_profile.h"
/* C2.01 task-context adapters. No module names, presets or artwork live here.
 * The reserved state is session-lifetime QEMU RAM, disjoint from image pools,
 * file staging, page tables, Loader telemetry and module instance storage. */
#include "z6iii_c201_port.h"
#include "card_services.h"
#include "z63_mem.h"
#include "resume.h"
#define DELTA 0x9d5a00000ULL
#define Z63_PTP_VALIDATE 0x40830250ULL
#define Z63_PTP_EXECUTE 0x4083025CULL
#define Z63_PTP_VALIDATE2 0x40830360ULL
#define Z63_PTP_EXECUTE2 0x4083036CULL
#define Z63_PTP_VALIDATE_ORIG 0x40831118ULL
#define Z63_PTP_EXECUTE_ORIG 0x408311D4ULL
#define Z63_PTP_DATA_IN 0x408315C4ULL
#define Z63_PTP_RESPONSE 0x408313F0ULL
#define Z63_CACHE_SYNC z63_c201_cache_sync_exec
#define ALLOC ((void *(*)(uint32_t,uint32_t))0x40d32d00ULL)
#define FREE ((void (*)(void *))0x40d32d40ULL)
#define OPEN ((int32_t (*)(const char *,uint32_t,uint32_t))0x402e3674ULL)
#define READ ((int32_t (*)(int32_t,void *,uint32_t,uint32_t *))0x402e3774ULL)
#define WRITE ((int32_t (*)(int32_t,const void *,uint32_t,uint32_t *))0x402e37e0ULL)
#define CLOSE ((int32_t (*)(int32_t))0x402e36d4ULL)
#define MKDIR ((int32_t (*)(const char *))0x402e3b18ULL)
#define MODULE_CAPACITY 32u
#define LIMIT 48u
#define OPTIONS 144u
#define FRAME_ICON_FIRST 0xf000u
#define FRAME_STOCK_ROWS 127u
#define FRAME_EXT_ROWS LIMIT
#define FRAME_ROWS (FRAME_STOCK_ROWS+FRAME_EXT_ROWS)
#define FRAME_ROW_SIZE 0x2cu
#define FRAME_EXT_WIDGET_FIRST 0x3e4eu
typedef struct {uint64_t event,callback,predicate,target;} native_event_t;
typedef struct {
 uint8_t rows[FRAME_ROWS][FRAME_ROW_SIZE];
 const native_event_t *events[FRAME_ROWS];
 native_event_t stock_events[16],extension_events[16];uintptr_t callbacks[5];
 void (*stock_populate)(void *);uint32_t codec,count,drawn,stock_count;
 uint32_t presets[LIMIT];char labels[LIMIT][32];uint16_t picker_labels[LIMIT][32];
} native_frame_size_t;
#include "card_video_types.inc"
#include "card_menu_types.inc"
#include "card_grid_types.inc"
#include "card_ble_types.inc"
/* Native enum adapter state is heap-owned and defined by card_enum.inc. */
typedef struct native_enum_state native_enum_state_t;
typedef struct release_ui_state release_ui_state_t;
typedef struct shutter_audio_state shutter_audio_state_t;
typedef struct font_ext_state font_ext_state_t;
typedef struct {
 void (*callback)(void *);void *ctx;uint64_t next;uint32_t interval,published;
} host_periodic_t;
typedef struct {void *ring,*tx;uint32_t seq;z63_status_t (*forward_log)(uint32_t,const char *,const char *);uint16_t op_min,op_max;z63_ptp_handler_fn handler;void *context;uintptr_t owner_start;size_t owner_size;uint32_t saved_validate,saved_execute,saved_validate2,saved_execute2;int hooks_live;int32_t push_fd;uint32_t push_total,push_written,push_used,push_crc;uint8_t *push_buf;char push_path[64];z63_ptp_debug_ops_t ops;} ptp_service_t;
typedef struct {
 host_periodic_t periodic[MODULE_CAPACITY];ptp_service_t ptp;uintptr_t initializing_text;size_t initializing_size;
 struct {uintptr_t start;size_t size;} callback_text[MODULE_CAPACITY];
 uint32_t overlay_saved[8];
 uint32_t gps_imenu_box[2][4];
 uint64_t gps_imenu_next_ms;
 uint32_t overlay_saved_enable,overlay_bank,periodic_running;
 uint8_t overlay_liveview,overlay_clear_pending,overlay_lock,gps_imenu_active,shutdown_unhooked;
 uint8_t gps_imenu_row[1000];
 uint32_t magic,published,video_menu,menu_count;
 uint32_t hsfc_installed,hsfc_enabled;
 uint32_t executions;int32_t entry_rc[MODULE_CAPACITY];uint32_t icons_registered,options_registered;
 z63_api_extended_t api[MODULE_CAPACITY];z63_menu_item_t menu[NATIVE_MENU_CAPACITY];char menu_ids[NATIVE_MENU_CAPACITY][64];uint32_t native_menu_target[NATIVE_MENU_CAPACITY];
 z63_video_ui_registration_t registration;
 z63_video_ui_option_t options[OPTIONS];char labels[OPTIONS][32];char menu_id[64];
 video_icon_resource_t icons[LIMIT],picker_icons[LIMIT],standby_icons[LIMIT];
 uint8_t *icon_memory;
 uint8_t *records[32];uint32_t record_sizes[32], defined_records, initializing_records;
 /* Initialization transaction: never retain callbacks from a failed image. */
 z63_menu_item_t saved_menu[NATIVE_MENU_CAPACITY];uint32_t saved_menu_count,saved_native_target[NATIVE_MENU_CAPACITY];
 native_list_t *lists[NATIVE_MENU_CAPACITY+1];uint32_t native_lists_installed;const native_event_t *native_parent_actions;
 int8_t root_map[MODULE_CAPACITY];uint8_t root_arrow[MODULE_CAPACITY];uint32_t root_count;uint16_t root_labels[MODULE_CAPACITY][96];
 native_list_t *dynamic_lists[NATIVE_DYNAMIC_COUNT];z63_native_list_registration_t dynamic_registration[NATIVE_DYNAMIC_COUNT];
 z63_wifi_ops_t wifi_ops;z63_wifi_status_t wifi_status;uint64_t wifi_ready;
 grid_adapter_t *grid;native_enum_state_t *enums[5];
 int32_t directory_handle;uint32_t directory_open;
 uint8_t *nor_raster,*nor_planes,*action_stack,*nand_dma,*io_bounce;
 shutter_audio_state_t *shutter_audio;
 font_ext_state_t *font_ext;
 void (*pending_action)(void *);void *pending_ctx;
 uint32_t action_busy,action_ready,nor_mapping,nor_overlay;
 uint64_t nor_bytes;
 int32_t action_result;

 native_frame_size_t frame;video_ui_state_t video;
 c201_ble_state_t ble;
 z63_ble_ops_t ble_ops;
 z63_release_ui_ops_t release_ops;
#if Z63_LIVE_PHOTO_QEMU
 z63_capture_diag_ops_t capture_ops;
#endif
#if Z63_HSFC_RAW_QEMU
 z63_hsfc_diag_ops_t hsfc_diag_ops;
 void *hsfc_diag_session;
#endif
 release_ui_state_t *release_ui;
#if Z63_OPEN_GATE_QEMU
 z63_movie_diag_ops_t movie_settings_ops, movie_capture_ops;
 uint32_t movie_kbps;
 uint8_t movie_matrix[36];
#endif
 uint32_t probe[2][16];
 z63_writer_service_t writer_ops;
 uint32_t my_menu_pending;
 uint64_t menu_next_ms,ble_start_ms;
 /* Withdrawn at power-down, put back if the body keeps running. */
 resume_words_t saved_words;grid_adapter_t *saved_grid;void *saved_resident;
 uint64_t saved_trace;uint32_t saved_trace_config,resume_task;
} services_t;
#define STATE ((services_t *)0xa16590000ULL)
#define FRAME (&STATE->frame)
_Static_assert(sizeof(services_t)<=0x10000,"Port state reservation");
#include "card_writer.inc"
#include "card_my_menu.inc"

static void *service_alloc(size_t n,size_t align){
 if(!n||n>0x400000||align>4096||(align&&(align&(align-1))))return NULL;
 if(align<sizeof(void *))align=sizeof(void *);
 void *raw=ALLOC((uint32_t)(n+align+sizeof(void *)),0);if(!raw)return NULL;
 void **p=(void **)(((uintptr_t)raw+sizeof(void *)+align-1)&~(uintptr_t)(align-1));
 p[-1]=raw;return p;
}
static void service_free(void *p){if(p)FREE(((void **)p)[-1]);}
#include "../common/card_ptp_debug.inc"
static int equal(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static unsigned string_copy(char *out,const char *in,unsigned cap){unsigned n=0;while(n<cap&&in[n]){out[n]=in[n];n++;}if(n==cap)return 0;out[n]=0;return 1;}
static void *native_menu(uint32_t id){return ((void *(*)(uint32_t,uint32_t))0x403edb18ULL)(2,id);}
static uint8_t *native_current_menu(void){return ((uint8_t *(*)(void))0x403ee214ULL)();}
static int native_selected(uint32_t id){uint8_t *m=native_current_menu();return !m||*(uint16_t *)(m+2)!=id?-1:*(uint16_t *)(m+0x32)+*(uint16_t *)(m+0x58);}
static uint32_t frame_codec(void){switch(((uint32_t (*)(uint32_t))0x403ffcd0ULL)(0x6000f06)){case 6:return 0;case 2:case 3:return 1;case 4:return 2;default:return 3;}}
/* Stock C2.01 frame-rate resource IDs, derived from the 79-row OEM grid
 * descriptor in the pinned EG. That packed resource section is not mapped at
 * its file VA in the live OS. No extension resources or presets are listed. */
static int stock_icon(uint32_t id){
 static const uint16_t ids[]={0x577,0x579,0x57b,0x57d,0x57f,0x581,0x583,0x585,0x587,0x589,0x75f,0x761,0x763,0x765,0x767,0x769,0x7e1,0x7e3,0x7e5,0x804,0x806,0x808,0x80a,0x9fd,0x9fe,0xa5a,0xa5b,0xac4,0xac6,0x15d3,0x15d5,0x15d7,0x15d9,0x16c9,0x16cb,0x1844,0x1845,0x1847,0x1849,0x184b,0x184d,0x184f,0x1851,0x1853,0x1855,0x1857,0x1859,0x185b,0x185d,0x185f,0x1861,0x1863,0x1865,0x1867,0x1869,0x186b,0x186d,0x186f,0x1871,0x1873,0x1875,0x1877,0x1879,0x187b,0x187d,0x187f,0x1881,0x1883,0x1885};
 for(unsigned i=0;i<sizeof(ids)/sizeof(*ids);i++)if(ids[i]==id)return 1;
 return 0;
}
static int frame_apply(uint32_t);
static void frame_configure(void);
extern void video_picker_title_native(const video_ui_widget_t *,unsigned);
#include "card_video.inc"
void frame_parent_icon(void *widget,uint32_t stock){uint32_t icon=video_ui_active_icon();((void (*)(void *,uint32_t))0x4040a1acULL)(widget,icon?FRAME_ICON_FIRST+icon-VIDEO_ICON_FIRST:stock);}
void frame_image_resource(int32_t *id,uint8_t *out){const video_icon_resource_t *r=video_ui_resource(*id);unsigned i=(uint32_t)*id-FRAME_ICON_FIRST;if(!r&&i<STATE->registration.icon_count)r=&STATE->icons[i];if(!r){((void (*)(int32_t *,void *))0x40339a60ULL)(id,out);return;}*(uint16_t *)out=0x100;*(uint32_t *)(out+4)=r->size;*(const void **)(out+16)=r->png;}
#include "card_png.inc"
#include "card_alias.inc"
static int path_eq(const char *a,const char *b){while(*a&&*b){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x=(char)(x+('a'-'A'));if(y>='A'&&y<='Z')y=(char)(y+('a'-'A'));if(x!=y)return 0;}return *a==*b;}
static int native_path(char *out,const char *path){
#ifdef PTP_BOARD
 char drv=(char)PTP_BOARD[392];if(drv!='A'&&drv!='B')drv='A';
 unsigned sfn=PTP_BOARD[393];
#else
 char drv='A';unsigned sfn=1;
#endif
 if(path_eq(path,"rw265.backup.bin")){string_copy(out,"A:\\NIKONR~1\\DATA\\NOR\\RW265.BIN",159);out[0]=drv;return 1;}
 if(path_eq(path,"rw265.backup.sha256")){string_copy(out,"A:\\NIKONR~1\\DATA\\NOR\\RW265.SHA",159);out[0]=drv;return 1;}
 if(path_eq(path,"nisi.backup.bin")){string_copy(out,"A:\\NIKONR~1\\DATA\\NAND\\NISI.BIN",159);out[0]=drv;return 1;}
 if(path_eq(path,"nisi.backup.sha256")){string_copy(out,"A:\\NIKONR~1\\DATA\\NAND\\NISI.SHA",159);out[0]=drv;return 1;}
 const char *original=path;const char *root="NikonRuntime/";for(unsigned i=0;root[i];i++)if(path[i]!=root[i])return 0;path+=13;
 /* Validate traversal before consulting card-supplied aliases. */
 for(const char *p=path;*p;p++)if(*p=='\\'||(*p=='.'&&p[1]=='.'))return 0;
 if(!sfn){
  memcpy(out,"A:\\NikonRuntime\\",16);out[0]=drv;unsigned pos=16;
  while(*path){const char *end=path;while(*end&&*end!='/')end++;unsigned len=end-path;
   if(!len||len>64||path[0]=='.')return 0;
   for(unsigned i=0;i<len;i++){char c=path[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return 0;if(pos>=140)return 0;out[pos++]=c;}
   if(*end){if(pos>=140)return 0;out[pos++]='\\';}
   path=*end?end+1:end;
  }out[pos]=0;return 1;
 }
 int mapped=card_indexed_alias(original+6,out,160);
 if(mapped){if(mapped>0)out[0]=drv;return mapped>0;}
 memcpy(out,"A:\\NIKONR~1\\",12);out[0]=drv;unsigned pos=12;
 while(*path){const char *end=path;while(*end&&*end!='/')end++;unsigned len=end-path;if(!len||len>64)return 0;
  unsigned dot=len;for(unsigned i=0;i<len;i++)if(path[i]=='.'){dot=i;break;}
  if(!dot||path[0]=='.')return 0;
  unsigned base=dot>8?6:dot;
  for(unsigned i=0;i<base;i++){char c=path[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;out[pos++]=c>='a'&&c<='z'?c-32:c;}
  if(dot>8){out[pos++]='~';out[pos++]='1';}
  if(dot<len){out[pos++]='.';if(len-dot-1>3)return 0;for(unsigned i=dot+1;i<len;i++){char c=path[i];out[pos++]=c>='a'&&c<='z'?c-32:c;}}
  if(pos>140)return 0;if(*end)out[pos++]='\\';path=*end?end+1:end;
 }out[pos]=0;return 1;
}
static void ensure_parent_dirs(const char *path){
 char dir[160];
 for(unsigned i=3;path[i]&&i<sizeof(dir)-1;i++){
  if(path[i]=='\\'){memcpy(dir,path,i);dir[i]=0;(void)MKDIR(dir);}
 }
}
static void shutter_audio_note_wav_path(const char *);
static int32_t f_open(const char *p,uint32_t mode){char path[160];if(!native_path(path,p))return Z63_ERR_INVALID;uint32_t flags;if(mode==Z63_O_RDONLY)flags=0;else if(mode==(Z63_O_WRONLY|Z63_O_CREAT|Z63_O_TRUNC))flags=0x301;else return Z63_ERR_UNSUPPORTED;int32_t fd=OPEN(path,flags,0);if(fd<0&&flags==0x301){ensure_parent_dirs(path);fd=OPEN(path,flags,0);}if(fd>=0&&mode==Z63_O_RDONLY)shutter_audio_note_wav_path(p);return fd<0?Z63_ERR_IO:fd;}
static void dma_sync_read(void *buf,uint32_t len){
 uintptr_t a=(uintptr_t)buf,e=a+len;
 __asm__ volatile("dsb sy":::"memory");
 for(a&=~63ULL;a<e;a+=64ULL)__asm__ volatile("dc civac,%0"::"r"(a):"memory");
 __asm__ volatile("dsb sy":::"memory");
}
static int32_t f_read(int32_t fd,void *p,size_t n){
 if(!p||n>INT32_MAX)return Z63_ERR_INVALID;
 if(!n)return 0;
 if(!STATE->io_bounce){STATE->io_bounce=service_alloc(4096u,512u);if(!STATE->io_bounce)return Z63_ERR_NOMEM;}
 size_t total=0;
 while(total<n){
  size_t rem=n-total;
  uint32_t chunk=rem>4096u?4096u:(uint32_t)rem;
  uint32_t got=0;
  dma_sync_read(STATE->io_bounce,chunk);
  int32_t rc=READ(fd,STATE->io_bounce,chunk,&got);
  dma_sync_read(STATE->io_bounce,got<=chunk?got:chunk);
  if(rc||got>chunk)return Z63_ERR_IO;
  if(got)memcpy((uint8_t *)p+total,STATE->io_bounce,got);
  total+=got;
  if(got<chunk)break;
 }
 return (int32_t)total;
}
static int32_t f_write(int32_t fd,const void *p,size_t n){if(n>UINT32_MAX)return Z63_ERR_INVALID;uintptr_t a=(uintptr_t)p;if(a>=0x40a00000&&a<0x40b20000)p=(void *)(a+DELTA);ptp_clean_dma(p,(uint32_t)n);uint32_t got=0;return WRITE(fd,p,n,&got)?Z63_ERR_IO:(int32_t)got;}
static z63_status_t f_close(int32_t fd){return CLOSE(fd)?Z63_ERR_IO:Z63_OK;}
static int64_t f_seek(int32_t fd,int64_t off,uint32_t whence){
 if(off<INT32_MIN||off>INT32_MAX||whence>2)return Z63_ERR_INVALID;
 uint32_t position=UINT32_MAX;
 ((int32_t (*)(int32_t,int32_t,uint32_t,uint32_t *))0x402e384cULL)(fd,(int32_t)off,whence,&position);
 return position==UINT32_MAX?Z63_ERR_IO:(int64_t)position;
}
/* Enumerate on the boot drive. A build-time manifest cannot see user WAVs. */
#define DIR_OPEN ((uint32_t (*)(const char *,int32_t *))0x402e695cULL)
#define DIR_NEXT ((uint32_t (*)(int32_t,void *))0x402e6a0cULL)
#define DIR_CLOSE ((uint32_t (*)(int32_t))0x402e6a5cULL)
static int32_t directory_open(const char *path){
 if(!path||STATE->directory_open)return Z63_ERR_BUSY;
 char dir[160];
 if(!native_path(dir,path))return Z63_ERR_INVALID;
 unsigned n=0;while(dir[n])n++;
 if(n<=3)return Z63_ERR_INVALID;
 if(dir[n-1]=='\\')dir[n-1]=0;
 int32_t handle=-1;
 if(DIR_OPEN(dir,&handle)||handle<0)return Z63_ERR_IO;
 STATE->directory_handle=handle;
 STATE->directory_open=1;
 return 1;
}
static z63_status_t directory_read(int32_t fd,z63_dir_entry_t *entry){
 if(fd!=1||!STATE->directory_open||!entry)return Z63_ERR_INVALID;
 for(;;){
  uint8_t raw[0x220] __attribute__((aligned(8)))={0};
  uint32_t rc=DIR_NEXT(STATE->directory_handle,raw);
  if(rc==0x80000030u)return Z63_ERR_UNAVAILABLE;
  if(rc)return Z63_ERR_IO;
  if(raw[0x20e]&0x0eu)continue;
  unsigned lfn=raw[14]||raw[15],i;
  for(i=0;i<(lfn?sizeof(entry->name):13u);i++){
   unsigned c=lfn?(unsigned)raw[14+2*i]+256u*raw[15+2*i]:raw[i];
   if(!c)break;
   if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||
        c=='_'||c=='-'||c=='.')){i=0;break;}
   entry->name[i]=(char)(c>='A'&&c<='Z'?c+32:c);
  }
  if(!i||i>=(lfn?sizeof(entry->name):13u)||entry->name[0]=='.')continue;
  entry->name[i]=0;
  entry->type=(raw[0x20e]&16)?Z63_DIR_ENTRY_DIR:Z63_DIR_ENTRY_FILE;
  uint64_t size;memcpy(&size,raw+0x218,8);
  entry->size_bytes=size>UINT32_MAX?UINT32_MAX:(uint32_t)size;
  return Z63_OK;
 }
}
static z63_status_t directory_close(int32_t fd){
 if(fd!=1||!STATE->directory_open)return Z63_ERR_INVALID;
 STATE->directory_open=0;
 return DIR_CLOSE(STATE->directory_handle)?Z63_ERR_IO:Z63_OK;
}


/* Guarded session records: compare every byte; these are shadow records, never
 * undocumented sensor/ISP hardware writes. First CAS seeds the declared baseline. */
/* Logical native RAM bindings: no property flush or persistent setter. */
static volatile uint32_t *native_record(uint32_t id){
 switch(id){case 16:return (void *)0xa03f14210ULL;case 17:return (void *)0xa0305f8b0ULL;case 19:return (void *)0xa03f1003cULL;default:return NULL;}
}
static int standby_native_valid(uint32_t value){return (value>=3&&value<=8)||value==11||value==12;}
static z63_status_t ram_read(uint32_t id,uint32_t off,void *out,size_t n){
 if(off||!out||!n)return Z63_ERR_INVALID;
 volatile uint32_t *native=native_record(id);
 if(native){
  if(n!=4)return Z63_ERR_INVALID;
  uint32_t value=__atomic_load_n(native,__ATOMIC_ACQUIRE);
  if(id==19){if(!standby_native_valid(value))return Z63_ERR_MISMATCH;if(value==12)value=UINT32_MAX;}
  memcpy(out,&value,4);return Z63_OK;
 }
 if(id>=32||STATE->record_sizes[id]!=n)return Z63_ERR_MISMATCH;
 memcpy(out,STATE->records[id],n);return Z63_OK;
}
static z63_status_t record_create(uint32_t id,const void *baseline,size_t n){
 if(id>=32||native_record(id)||!baseline||!n||n>65536)return Z63_ERR_INVALID;
 if(STATE->record_sizes[id])return Z63_ERR_BUSY;
 uint8_t *copy=ALLOC(n,0);if(!copy)return Z63_ERR_NOMEM;
 memcpy(copy,baseline,n);STATE->records[id]=copy;STATE->record_sizes[id]=n;return Z63_OK;
}
static void record_clear(uint32_t id){
 memset(STATE->records[id],0,STATE->record_sizes[id]);
 FREE(STATE->records[id]);STATE->records[id]=NULL;STATE->record_sizes[id]=0;
 STATE->defined_records&=~(1u<<id);
 STATE->initializing_records&=~(1u<<id);
}
#include "card_shutter_audio.inc"
static void og_live_cfg_sync(uint32_t id,const void *data,size_t n){
 volatile uint32_t *cfg=(volatile uint32_t *)0xa165bf020ULL;
 if(id==6&&n>=16){
  const uint32_t *f=(const uint32_t *)data;
  cfg[1]=f[0];cfg[2]=f[1];cfg[3]=f[2];
  __atomic_store_n(&cfg[0],f[3],__ATOMIC_RELEASE);
 }else if(id==9&&n>=16){
  const uint32_t *f=(const uint32_t *)data;
  cfg[4]=(f[3]>>8)&0xffu;
  __atomic_store_n(&cfg[0],f[3]&1u,__ATOMIC_RELEASE);
 }
}
static z63_status_t record_define(uint32_t id,const void *baseline,size_t n){
 if(!STATE->initializing_text)return Z63_ERR_DENIED;
 z63_status_t rc=record_create(id,baseline,n);
 if(rc==Z63_OK){
  STATE->defined_records|=1u<<id;
  STATE->initializing_records|=1u<<id;
  if(id==15)shutter_audio_note_stock(baseline,n);
  og_live_cfg_sync(id,baseline,n);
 }
 return rc;
}
static z63_status_t record_remove(uint32_t id,const void *expected,size_t n){
 if(id>=32||!expected||!n)return Z63_ERR_INVALID;
 if(!(STATE->defined_records&(1u<<id))||STATE->record_sizes[id]!=n||
    memcmp(STATE->records[id],expected,n))return Z63_ERR_MISMATCH;
 record_clear(id);
 return Z63_OK;
}
/* Match card_ble.inc: clean the writable RAM alias, invalidate executable VA. */
static void hsfc_sync_instruction(uintptr_t alias, uintptr_t execute)
{
 __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %1\n dsb ish\n isb"
                  :: "r"(alias), "r"(execute) : "memory");
}
#include "card_hsfc.inc"
#include "card_font_ext.inc"
static z63_status_t ram_write(uint32_t id,uint32_t off,const void *expected,const void *next,size_t n){
 if(off||!expected||!next||!n)return Z63_ERR_INVALID;
 if(id==10)return hsfc_write(expected,next,n);
 if(id==18)return font_ext_write(expected,next,n);
 volatile uint32_t *native=native_record(id);
 if(native){
  if(n!=4)return Z63_ERR_INVALID;uint32_t want,value;
  memcpy(&want,expected,4);memcpy(&value,next,4);
  if(id==19){
   if(want==UINT32_MAX)want=12;if(value==UINT32_MAX)value=12;
   if(!standby_native_valid(want)||!standby_native_valid(value))return Z63_ERR_INVALID;
  }
  if(!__atomic_compare_exchange_n(native,&want,value,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return Z63_ERR_MISMATCH;
  if(id==17){
   /* Unlock all 36 languages in Nikon's native Setup -> Language menu in RAM:
    * 0x405c6248: UI populate cbz w0 -> nop (show all 36 rows);
    * 0x410e9abc: is_language_allowed b.ne -> mov w0, #1;
    * 0x410ea3b4: property 0x2001b00 init b.ne -> nop + re-run 0x410ea394().
    * Zero SNOR flash writes. */
   if(*(const uint32_t *)0x405c6248ULL==0x340000a0u &&
      *(const uint32_t *)0x410e9abcULL==0x54000061u &&
      *(const uint32_t *)0x410ea3b4ULL==0x540000e1u){
    *(uint32_t *)(0x405c6248ULL+DELTA)=0xd503201fu; /* nop */
    *(uint32_t *)(0x410e9abcULL+DELTA)=0x52800020u; /* mov w0, #1 */
    *(uint32_t *)(0x410ea3b4ULL+DELTA)=0xd503201fu; /* nop */
    z63_c201_cache_sync_exec((void *)(0x405c6248ULL+DELTA),4);
    z63_c201_cache_sync_exec((void *)(0x410e9abcULL+DELTA),4);
    z63_c201_cache_sync_exec((void *)(0x410ea3b4ULL+DELTA),4);
    ((void (*)(void))0x410ea394ULL)();
   }
  }
  if(id==19){
   uint32_t effective=((uint32_t (*)(void *))0x40d65658ULL)(NULL);
   __atomic_store_n((uint32_t *)0xa0338ddb4ULL,effective,__ATOMIC_RELEASE);
   ((uint32_t (*)(uint32_t))0x40d65fa4ULL)(0);
  }return Z63_OK;
 }
 if(id>=32||n>65536)return Z63_ERR_INVALID;
 if(!STATE->record_sizes[id]){z63_status_t rc=record_create(id,expected,n);if(rc!=Z63_OK)return rc;}
 if(STATE->record_sizes[id]!=n||memcmp(STATE->records[id],expected,n))return Z63_ERR_MISMATCH;
 memcpy(STATE->records[id],next,n);
 if(id==15)shutter_audio_apply(next,n);
 og_live_cfg_sync(id,next,n);
 return Z63_OK;
}
static int native_list_copy(unsigned,const z63_menu_item_t *);
static int native_lists_publish(void);
static z63_status_t native_dynamic_register(const z63_native_list_registration_t *);
static z63_status_t native_dynamic_open(uint32_t);
static z63_status_t native_dynamic_is_open(uint32_t,uint32_t *);
static z63_status_t native_grid_register(const z63_grid_ui_registration_t *);
static int native_grid_publish(void);
static z63_status_t native_enum_register(const z63_native_enum_registration_t *);
static int native_enum_publish(void);
static void native_enum_abort(void);
static void *native_enum_resolve(uint32_t,uint32_t);
static z63_status_t native_menu_unregister(const z63_menu_item_t *);
static z63_status_t release_attach(const z63_release_option_t *);
static z63_status_t release_select(const z63_release_option_t *, uint32_t);
static z63_status_t release_detach(const z63_release_option_t *);
static z63_status_t menu_register(const z63_menu_item_t *item){if(!item||!item->id||!item->on_change)return Z63_ERR_INVALID;unsigned i;for(i=0;i<STATE->menu_count;i++)if(equal(item->id,STATE->menu_ids[i]))break;if(i==NATIVE_MENU_CAPACITY)return Z63_ERR_NOMEM;if(!string_copy(STATE->menu_ids[i],item->id,64))return Z63_ERR_INVALID;if(!native_list_copy(i,item))return Z63_ERR_NOMEM;STATE->menu[i]=*item;STATE->menu[i].id=STATE->menu_ids[i];if(i==STATE->menu_count)STATE->menu_count++;return Z63_OK;}
static z63_status_t poll(z63_input_event_t *e){(void)e;return Z63_ERR_IO;}
extern __attribute__((visibility("hidden"))) void video_picker_title_load(void);
static int hooks(int install);
static z63_status_t video_register(const z63_video_ui_registration_t *r){
 if(STATE->published||!r||r->struct_size!=sizeof(*r)||!r->icons||!r->options||!r->get_selected_value||!r->icon_count||r->icon_count>LIMIT||!r->option_count||r->option_count>OPTIONS||r->surfaces!=31)return Z63_ERR_INVALID;
 unsigned m;for(m=0;m<STATE->menu_count;m++)if(equal(STATE->menu_ids[m],r->menu_id))break;if(m==STATE->menu_count)return Z63_ERR_INVALID;
 unsigned total=0;
 for(unsigned i=0;i<r->icon_count;i++){if(!r->icons[i].png||r->icons[i].png_size<33||r->icons[i].png_size>8192||total>65536-r->icons[i].png_size)return Z63_ERR_INVALID;total+=r->icons[i].png_size;}
 for(unsigned i=0;i<r->option_count;i++)if(r->options[i].icon_index>=r->icon_count||r->options[i].codec>2||!r->options[i].label)return Z63_ERR_INVALID;
 if(!hooks(0))return Z63_ERR_MISMATCH;
 uint8_t *memory=ALLOC(total+r->icon_count*5120,0);if(!memory)return Z63_ERR_NOMEM;STATE->icon_memory=memory;
 for(unsigned i=0;i<r->icon_count;i++){memcpy(memory,r->icons[i].png,r->icons[i].png_size);STATE->icons[i]=(video_icon_resource_t){memory,r->icons[i].png_size};memory+=r->icons[i].png_size;}
 for(unsigned i=0;i<r->icon_count;i++){z63_ui_icon_t source={STATE->icons[i].png,STATE->icons[i].size};if(!adapt_icon(&source,&STATE->picker_icons[i],&STATE->standby_icons[i],memory)){FREE(STATE->icon_memory);STATE->icon_memory=0;return Z63_ERR_INVALID;}memory+=5120;}
 for(unsigned i=0;i<r->option_count;i++){STATE->options[i]=r->options[i];memset(STATE->labels[i],0,32);if(!string_copy(STATE->labels[i],r->options[i].label,32)){FREE(STATE->icon_memory);STATE->icon_memory=0;return Z63_ERR_INVALID;}STATE->options[i].label=STATE->labels[i];}
 if(!string_copy(STATE->menu_id,r->menu_id,64)){FREE(STATE->icon_memory);STATE->icon_memory=0;return Z63_ERR_INVALID;}
 STATE->registration=*r;STATE->registration.menu_id=STATE->menu_id;STATE->registration.options=STATE->options;STATE->registration.icons=NULL;STATE->video_menu=m;return Z63_OK;
}
#include "card_ble.inc"
#include "../common/card_wifi.inc"
static int host_poll_ready(void);
static void host_poll_run(void);
static void c201_shutdown_unhook(void);
#include "card_nor.inc"
#define OG_TRACE_RING_SLOT (*(volatile uint64_t *)0xa165bf010ULL)
extern __attribute__((visibility("hidden"))) void og_trace_plan(void);
extern __attribute__((visibility("hidden"))) void og_observe_frontend(void);
static void og_trace_patch(uintptr_t addr,uint32_t stock,uint32_t op,void (*fn)(void)){
 if(*(const uint32_t *)addr==stock){
  *(uint32_t *)(addr+DELTA)=op|((((uintptr_t)fn-addr)/4)&0x3ffffffu);
  z63_c201_cache_sync_exec((void *)(addr+DELTA),4);
 }
}
#if Z63_OG_HEVC_PROBE
extern __attribute__((visibility("hidden"))) void og_observe_codec(void);
#endif
static void og_trace_install(void){
 if(OG_TRACE_RING_SLOT)return;
 uint8_t *buf=ALLOC(4128,0);if(!buf)return;
 memset(buf,0,4128);
 *(uint32_t *)buf=0x5452474fu;
 __atomic_store_n((volatile uint64_t *)0xa165bf010ULL,(uint64_t)(uintptr_t)buf,__ATOMIC_RELEASE);
 STATE->probe[0][0]=(uint32_t)(uintptr_t)buf;
 STATE->probe[0][1]=(uint32_t)((uintptr_t)buf>>32);
 /* Control build keeps the same heap allocation and UI but leaves
  * both OEM call sites untouched. Build in a separate output directory. */
#if defined(Z63_OG_TRACE_CONTROL) && Z63_OG_TRACE_CONTROL
 return;
#endif
 /* Observation build. Keep the OEM geometry, budget and container together
  * until a matching continuous sensor mode has been verified on C2.01.
  * Keep the legacy restores below for warm boots from earlier Ports. */
#if Z63_OG_HEVC_PROBE
 og_trace_patch(0x402fd5acULL,0x97fffa2eu,0x94000000u,og_observe_codec);
#endif
 og_trace_patch(0x4105d288ULL,0x52800202u,0x14000000u,og_trace_plan);
 og_trace_patch(0x4105e280ULL,0x79001275u,0x14000000u,og_observe_frontend);
 __asm__ volatile("dsb ish\n ic ialluis\n dsb ish\n isb":::"memory");
}
static void resume_start(void);
z63_status_t c201_services_publish(void)
{
    resume_start();
    writer_publish();
    og_trace_install();
    if (STATE->native_lists_installed && !publish_my_menu()) {
        if (!STATE->action_stack) STATE->action_stack=ALLOC(NOR_STACK_BYTES+16,0);
        if (STATE->action_stack && action_install(1)) {
            STATE->menu_next_ms=ble_uptime_ms()+250;
            __atomic_store_n(&STATE->my_menu_pending,1,__ATOMIC_RELEASE);
        }
    }
    /* Count from module publication, even after a warm restart. */
    __atomic_store_n(&STATE->ble_start_ms,ble_uptime_ms()+5000,__ATOMIC_RELEASE);
    return Z63_OK;
}
#include "../common/card_liveview.inc"
#include "../common/card_capture_dma.inc"
#include "../common/card_live_photo.inc"
#include "../common/card_open_gate.inc"
#define HSFC_PROP_GET C201_PROP_GET
#include "../common/card_hsfc_raw.inc"
#include "card_nand.inc"

z63_status_t c201_services_prepare(const z63rt_loader_t *loader,z63_c201_bindings_t *b){(void)loader;memset(STATE,0,sizeof(*STATE));writer_prepare();STATE->magic=0x53565250;ptp_debug_init(b->log_write);b->log_write=ptp_log;*(uint32_t *)0xa165bf000ULL=0;*(volatile uint64_t *)0xa165bf010ULL=0;memset((void *)0xa165bf020ULL,0,32);b->alloc_rw=service_alloc;b->free_rw=service_free;b->file_open=f_open;b->file_read=f_read;b->file_write=f_write;b->file_close=f_close;b->file_seek=f_seek;b->dir_open=directory_open;b->dir_read=directory_read;b->dir_close=directory_close;b->ram_table_write=ram_write;b->ram_table_read=ram_read;b->menu_register_item=menu_register;b->menu_poll_event=poll;b->overlay_get_fb=nor_fb;b->overlay_commit=nor_present;b->nor_read=C200_NOR_QEMU_TEST?nor_read:NULL;b->nand_read=C200_NAND_QEMU_TEST?nand_read:NULL;b->menu_defer=action_queue;b->liveview_read_luma=liveview_luma;b->task_poll_register=host_poll_register;return Z63_OK;}
const z63_api_t *c201_services_begin(const z63_api_t *api,const z63_loaded_module_t *module){
 if(!module||!module->user_ctx||STATE->executions>=sizeof(STATE->api)/sizeof(STATE->api[0]))return NULL;
 STATE->saved_menu_count=STATE->menu_count;
 memcpy(STATE->saved_menu,STATE->menu,sizeof(STATE->menu));
 memcpy(STATE->saved_native_target,STATE->native_menu_target,sizeof(STATE->native_menu_target));
 z63_api_extended_t *extended=&STATE->api[STATE->executions];
 z63_api_t *copy=&extended->base;*copy=*api;
 copy->struct_size=sizeof(*extended);
 writer_offer(extended);
 extended->ptp_debug=&STATE->ptp.ops;
 extended->hsfc_diag=NULL;
 extended->movie_diag=NULL;
#if Z63_OPEN_GATE_QEMU
 if ((api->caps & ZMOD_CAP_UI_MENU) && movie_available()) {
  const uint64_t capture_caps=ZMOD_CAP_MEM|ZMOD_CAP_CARD_FS|ZMOD_CAP_UI_MENU;
  STATE->movie_settings_ops = (z63_movie_diag_ops_t){
   .set_hevc_rate=movie_set_hevc_rate,
   .set_track_matrix=movie_set_track_matrix,
  };
  extended->movie_diag=&STATE->movie_settings_ops;
  if ((api->caps & capture_caps)==capture_caps) {
   STATE->movie_capture_ops = (z63_movie_diag_ops_t){
    movie_set_hevc_rate, movie_set_track_matrix, movie_trigger, movie_encode,
    movie_open, movie_finish,
   };
   extended->movie_diag=&STATE->movie_capture_ops;
  }
 }
#endif
 copy->fw_sha256=((const z63rt_loader_t *)module->user_ctx)->identity.digest;
 if(api->caps&ZMOD_CAP_UI_MENU){copy->video_ui_register=video_register;copy->native_list_register=native_dynamic_register;copy->native_list_open=native_dynamic_open;extended->native_list_is_open=native_dynamic_is_open;extended->menu_unregister_item=native_menu_unregister;copy->grid_ui_register=native_grid_register;copy->native_enum_register=native_enum_register;}
 if(api->caps&ZMOD_CAP_RAM_TABLE){
  copy->session_record_define=record_define;
  extended->session_record_remove=record_remove;
 }
 STATE->wifi_ops=(z63_wifi_ops_t){wifi_connect,wifi_disconnect,wifi_get_status};
 extended->wifi_sta=&STATE->wifi_ops;
 STATE->release_ops=(z63_release_ui_ops_t){release_attach,release_select,release_detach};
 extended->release_ui=api->caps&ZMOD_CAP_UI_MENU ? &STATE->release_ops : NULL;
#if Z63_LIVE_PHOTO_QEMU
 const uint64_t capture_caps=ZMOD_CAP_MEM|ZMOD_CAP_CARD_FS|ZMOD_CAP_UI_MENU;
 STATE->capture_ops.shutter_sequence=lp_shutter;
 STATE->capture_ops.encode=lp_encode;
 STATE->capture_ops.open_dcim=lp_open;
 STATE->capture_ops.remove_dcim=lp_remove;
 extended->capture_diag=(api->caps&capture_caps)==capture_caps ? &STATE->capture_ops : NULL;
 extended->capture_diag_encode_pcm=extended->capture_diag ? lp_encode_pcm : NULL;
#endif
#if Z63_HSFC_RAW_QEMU
 const uint64_t hsfc_caps=ZMOD_CAP_MEM|ZMOD_CAP_CARD_FS|ZMOD_CAP_RAM_TABLE|ZMOD_CAP_UI_MENU;
 if ((api->caps & hsfc_caps) == hsfc_caps) {
  STATE->hsfc_diag_ops = (z63_hsfc_diag_ops_t){
   &STATE->hsfc_diag_session, hsfc_diag_shutter, hsfc_diag_settings, hsfc_diag_encode,
   hsfc_diag_open, hsfc_diag_publish, hsfc_diag_remove,
  };
  extended->hsfc_diag = &STATE->hsfc_diag_ops;
 }
#endif
 STATE->initializing_records=0;
 STATE->initializing_text=0;STATE->initializing_size=0;
 for(unsigned i=0;i<module->info.segment_count;i++){
  const z63_zmod_segment_t *seg=&module->info.segments[i];
  if(seg->flags&ZMOD_SEG_X){STATE->initializing_text=(uintptr_t)module->image_base+seg->offset;STATE->initializing_size=seg->size;ptp_owner_start=STATE->initializing_text;ptp_owner_size=STATE->initializing_size;break;}
 }
 if(!ble_bind(copy,module))return NULL;
 return copy;
}
int c201_services_end(int rc){
 /* A publication failure may have exposed native references. Keep the image
  * sealed and stop autoload rather than free callbacks. */
 if(rc==Z63_OK){
  int ble_poll_requested=(STATE->ble.initializing && STATE->ble.initializing->action)||STATE->periodic[STATE->executions].callback;
  if(ble_poll_requested&&!STATE->action_stack)
   STATE->action_stack=ALLOC(NOR_STACK_BYTES+16,0);
  if(STATE->pending_action || (ble_poll_requested&&!STATE->action_stack) ||
     !action_install(ble_poll_requested) ||
     ((STATE->periodic[STATE->executions].callback||ble_poll_requested)&&!overlay_install())){
   uint32_t m=0;
   if(STATE->pending_action)m|=1u;
   if(ble_poll_requested&&!STATE->action_stack)m|=2u;
   if(!action_install(ble_poll_requested))m|=4u;
   if((STATE->periodic[STATE->executions].callback||ble_poll_requested)&&!overlay_install())m|=8u;
   *(volatile uint32_t *)0xa165f0198ULL=0x301u;
   *(volatile uint32_t *)0xa165f019cULL=m;
   rc=Z63_EXEC_SIMULATE_CRASH;
  }
  if(!native_enum_publish() ||
     (STATE->grid&&!STATE->grid->published&&!native_grid_publish()) ||
     (STATE->menu_count&&!native_lists_publish())){
   if(!*(volatile uint32_t *)0xa165f0198ULL){
    uint32_t m=0;
    if(!native_enum_publish())m|=1u;
    if(STATE->grid&&!STATE->grid->published&&!native_grid_publish())m|=2u;
    if(STATE->menu_count&&!native_lists_publish())m|=4u;
    *(volatile uint32_t *)0xa165f0198ULL=0x302u;
    *(volatile uint32_t *)0xa165f019cULL=m;
   }
   rc=Z63_EXEC_SIMULATE_CRASH;
  }
 }
 c201_ble_session_t *ble=STATE->ble.initializing;
 STATE->ble.initializing=NULL;
 if(ble){
  if(rc==Z63_OK)__atomic_store_n(&ble->published,1,__ATOMIC_RELEASE);
  else if(ble->handle&&ble_scan_unregister(ble,ble->handle)!=Z63_OK)rc=Z63_EXEC_SIMULATE_CRASH;
  else {ble->image_text=0;ble->action=NULL;}
 }
 if(rc==Z63_OK){
  STATE->periodic[STATE->executions].published=1;
  STATE->callback_text[STATE->executions].start=STATE->initializing_text;
  STATE->callback_text[STATE->executions].size=STATE->initializing_size;
 }
 else {STATE->periodic[STATE->executions].callback=NULL;(void)ptp_register_handler(0,0,NULL,NULL);}
 if (rc != Z63_OK && BRIDGE->owner == STATE->initializing_text) BRIDGE->pending = 0;
 STATE->initializing_text=0;STATE->initializing_size=0;
 STATE->entry_rc[STATE->executions++]=rc;
 if(rc==Z63_EXEC_SIMULATE_CRASH)return rc;
 if(rc==Z63_OK&&STATE->icon_memory&&!STATE->published){
  native_install_frame_size();STATE->published=1;
  if(!hooks(1)){
   *(volatile uint32_t *)0xa165f0198ULL=0x303u;
   *(volatile uint32_t *)0xa165f019cULL=0u;
   return Z63_EXEC_SIMULATE_CRASH;
  }
  STATE->icons_registered=STATE->registration.icon_count;
  STATE->options_registered=STATE->registration.option_count;
 }else if(rc!=Z63_OK&&!STATE->published){
  if(STATE->icon_memory)FREE(STATE->icon_memory);STATE->icon_memory=NULL;
  memset(&STATE->registration,0,sizeof(STATE->registration));
 }
 if(rc!=Z63_OK){
  for(unsigned i=0;i<32;i++)if(STATE->initializing_records&(1u<<i))record_clear(i);
  native_enum_abort();
  if(STATE->grid&&!STATE->grid->published){FREE(STATE->grid);STATE->grid=NULL;}
  memcpy(STATE->menu,STATE->saved_menu,sizeof(STATE->menu));STATE->menu_count=STATE->saved_menu_count;
  memcpy(STATE->native_menu_target,STATE->saved_native_target,sizeof(STATE->native_menu_target));
 }
 return rc;
}

/* Resource descriptors live in read-only firmware-bank block mappings, unlike
 * executable text, which already has a RAM alias. Copy only affected pages to
 * reserved session RAM and split their blocks; never write the firmware bank. */
#define SHADOW_BASE 0xa165b0000ULL
static uintptr_t resource_patch_address(uintptr_t address){
 uint64_t ttbr;__asm__ volatile("mrs %0,ttbr0_el1":"=r"(ttbr));
 volatile uint64_t *l1=(void *)(ttbr&0xfffffffff000ULL);
 volatile uint64_t *l2=(void *)(l1[(address>>30)&511]&0xfffffffff000ULL);
 volatile uint64_t *entry=&l2[(address>>21)&511];
 uint64_t block=*entry;
 /* The first word tracks bounded scratch allocation, initialized at prepare. */
 uint32_t *used=(void *)(SHADOW_BASE+0xf000);
 if((block&3)==1){
  if(*used>=14)return 0;
  uint64_t *table=(void *)(SHADOW_BASE+4096*(*used)++);
  uint64_t attrs=block&~0xffffffe00000ULL;
  uint64_t physical=block&0xffffffe00000ULL;
  for(unsigned i=0;i<512;i++)table[i]=(physical+4096*i)|attrs|3;
  __asm__ volatile("dsb ishst":::"memory");
  *entry=(uintptr_t)table|3;
  __asm__ volatile("dsb ishst\n tlbi vmalle1is\n dsb ish\n isb":::"memory");
 }
 if((*entry&3)!=3)return 0;
 uint64_t *table=(void *)(*entry&0xfffffffff000ULL);
 uint64_t *page=&table[(address>>12)&511];
 uintptr_t physical=*page&0xfffffffff000ULL;
 if(physical<SHADOW_BASE||physical>=SHADOW_BASE+0xe000){
  if(*used>=14)return 0;
  uintptr_t copy=SHADOW_BASE+4096*(*used)++;
  memcpy((void *)copy,(void *)(address&~4095ULL),4096);
  *page=copy|(*page&~0xfffffffff000ULL);
  __asm__ volatile("dsb ishst\n tlbi vmalle1is\n dsb ish\n isb":::"memory");
  physical=copy;
 }
 return physical+(address&4095);
}
typedef struct {uintptr_t address,original,target;unsigned kind;} hook_t;
static int hooks(int install){
 hook_t list[]={
  {0x40329cb4,0x40339a60,0,1},
  {0x40336db4,0x40339a60,0,1},
  {0x40336f3c,0x40339a60,0,1},
  {0x4034eaec,0x40339a60,0,1},
  {0x4059652c,0x4040a1ac,0,1},
  {0x40337654,0x40339f30,0,1},
  {0x40337504,0x40339f30,0,1},
  {0x404ecea4,0x404fb530,0,1},
  {0x4042a530,0x40409f44,0,1},
  {0x404edcdc,0x40409f44,0,1},
  {0x404f8444,0x404ed8e0,0,1},
  {0x404f8868,0x404ed8e0,0,1},
  {0x40477f9c,0x404fabcc,0,0},
  {0x404abf94,0x404fabcc,0,0},
  {0x404fa89c,0x404fabcc,0,0},
  {0x42b6c1b8,0x40339ac8,0,2},
  {0x42b6c1c0,0x40339b30,0,2},
  {0x403376dc,0xb9400a61,0xb94033e1,3},
  {0x403376f4,0xb9400a61,0xb94033e1,3},
  {0x404f4998,0xd10403ff,0,4}
 };
 list[0].target=(uintptr_t)frame_image_resource;
 list[1].target=(uintptr_t)frame_image_resource;
 list[2].target=(uintptr_t)frame_image_resource;
 list[3].target=(uintptr_t)frame_image_resource;
 list[4].target=(uintptr_t)frame_parent_icon;
 list[5].target=(uintptr_t)video_picker_title_load;
 list[6].target=(uintptr_t)video_ui_title_resource;
 list[7].target=(uintptr_t)video_ui_picker_close_slot;
 list[8].target=(uintptr_t)video_ui_standby_icon;
 list[9].target=(uintptr_t)video_ui_grid_icon;
 list[10].target=(uintptr_t)video_ui_picker_widget;
 list[11].target=(uintptr_t)video_ui_picker_widget;
 list[12].target=(uintptr_t)video_ui_picker_commit;
 list[13].target=(uintptr_t)video_ui_picker_commit;
 list[14].target=(uintptr_t)video_ui_picker_commit;
 list[15].target=(uintptr_t)video_ui_mapped_resource;
 list[16].target=(uintptr_t)video_ui_direct_resource;
 list[19].target=(uintptr_t)video_ui_picker_title;
 for(unsigned i=0;i<sizeof(list)/sizeof(*list);i++){
  const hook_t *h=&list[i];uint64_t before=h->original,after=h->target;
  if(h->kind<2){unsigned op=h->kind?0x94000000:0x14000000;before=op|(((h->original-h->address)/4)&0x3ffffff);after=op|(((h->target-h->address)/4)&0x3ffffff);}
  if(h->kind==4)after=0x14000000|(((h->target-h->address)/4)&0x3ffffff);
  if(install<0){
   if(h->kind<2){
    unsigned op=h->kind?0x94000000u:0x14000000u;
    uint32_t cur=*(const uint32_t *)h->address;
    if(cur!=(uint32_t)before&&(cur&0xfc000000u)==op){*(uint32_t *)(h->address+DELTA)=(uint32_t)before;z63_c201_cache_sync_exec((void *)(h->address+DELTA),4);}
   }else if(h->kind==2){
    if(*(const uint64_t *)h->address!=before){uintptr_t alias=resource_patch_address(h->address);if(alias){*(uint64_t *)alias=before;z63_c201_cache_sync_exec((void *)alias,8);}}
   }else if(h->kind==3){
    if(*(const uint32_t *)h->address==(uint32_t)after){*(uint32_t *)(h->address+DELTA)=(uint32_t)before;z63_c201_cache_sync_exec((void *)(h->address+DELTA),4);}
   }else if(h->kind==4){
    uint32_t cur=*(const uint32_t *)h->address;
    if(cur!=(uint32_t)before&&(cur&0xfc000000u)==0x14000000u){*(uint32_t *)(h->address+DELTA)=(uint32_t)before;z63_c201_cache_sync_exec((void *)(h->address+DELTA),4);}
   }
  }
  else if(!install){if(h->kind==2){if(*(const uint64_t *)h->address!=before)return 0;}else if(*(const uint32_t *)h->address!=(uint32_t)before)return 0;}
  else {uintptr_t alias=h->kind==2?resource_patch_address(h->address):h->address+DELTA;if(!alias)return 0;if(h->kind==2)*(uint64_t *)alias=after;else *(uint32_t *)alias=after;z63_c201_cache_sync_exec((void *)alias,8);}
 }
 for(unsigned i=0;i<6;i++){
  uintptr_t address=0x43aca638+i*0x38;
  uint64_t before=*(const uint64_t *)address;
  if(install<0){
   if(before==(uintptr_t)video_ui_stock_list){uintptr_t target=resource_patch_address(address);if(target)*(uintptr_t *)target=0x404ff730ULL;}
   else if(before==(uintptr_t)video_ui_raw_list){uintptr_t target=resource_patch_address(address);if(target)*(uintptr_t *)target=0x404ff828ULL;}
  }
  else if(!install){if(before!=0x404ff730&&before!=0x404ff828)return 0;}
  else {uintptr_t target=resource_patch_address(address);if(!target)return 0;*(uintptr_t *)target=before==0x404ff730?(uintptr_t)video_ui_stock_list:(uintptr_t)video_ui_raw_list;}
 }
 /* Frame-size parent events open the generic extended list. */
 for(unsigned i=0;i<16;i++){
  const native_event_t *event=(void *)(0x43cdb778ULL+i*32);
  if(install<0){
   if(event->target==0x118&&event->callback==(uintptr_t)frame_enter){uintptr_t target=resource_patch_address((uintptr_t)&event->callback);if(target)*(uintptr_t *)target=0x403c2c5cULL;}
  }else if(event->target==0x118&&event->callback==0x403c2c5c&&install>0){uintptr_t target=resource_patch_address((uintptr_t)&event->callback);if(!target)return 0;*(uintptr_t *)target=(uintptr_t)frame_enter;}
 }
 __asm__ volatile("dsb ish\n ic ialluis\n dsb ish\n isb":::"memory");return 1;
}

#include "card_menu.inc"

#include "card_grid.inc"

#include "card_enum.inc"

#include "card_release.inc"

static void restore_insn(resume_words_t *saved,uintptr_t addr,uint32_t stock,uint32_t branch_op){
 uint32_t cur=*(const uint32_t *)addr;
 if(cur!=stock&&(cur&0xfc000000u)==branch_op){
  resume_save(saved,addr,cur);
  *(uint32_t *)(addr+DELTA)=stock;
  z63_c201_cache_sync_exec((void *)(addr+DELTA),4);
 }
}
/* saved is NULL at prepare time, when STATE still holds an earlier session. */
static void clear_hooks(resume_words_t *saved){
 if(STATE->magic==0x53565250)__atomic_store_n(&STATE->grid,NULL,__ATOMIC_RELEASE);
 unpublish_my_menu();
 restore_insn(saved,0x403edb18ULL,0x7100181fu,0x14000000u);
 restore_insn(saved,0x402b39c4ULL,0xf9400408u,0x14000000u);
 restore_insn(saved,0x4123ccfcULL,0x97fec17eu,0x94000000u);
 restore_insn(saved,0x40327698ULL,0x17fffffcu,0x14000000u);
 restore_insn(saved,0x40ce5f54ULL,0xb9455e88u,0x14000000u);
 restore_insn(saved,0x40cf15fcULL,0x97ffd199u,0x94000000u);
 restore_insn(saved,0x40cf0878ULL,0x94000d5au,0x94000000u);
 __atomic_store_n((volatile uint64_t *)0xa165bf010ULL,0ULL,__ATOMIC_RELEASE);
 __atomic_store_n((volatile uint32_t *)0xa165bf020ULL,0u,__ATOMIC_RELEASE);
 restore_insn(saved,0x4105d288ULL,0x52800202u,0x14000000u);
 restore_insn(saved,0x4105e280ULL,0x79001275u,0x14000000u);
 restore_insn(saved,0x4105ec2cULL,0x79000028u,0x14000000u);
 restore_insn(saved,0x40d2224cULL,0x9b0a2508u,0x14000000u);
 restore_insn(saved,0x402fd5acULL,0x97fffa2eu,0x94000000u);
 restore_insn(saved,0x4105d140ULL,0x5281ad09u,0x14000000u);
 restore_insn(saved,0x4105ebb4ULL,0x79000429u,0x14000000u);
 restore_insn(saved,0x40d22258ULL,0xa9002a69u,0x14000000u);
 restore_insn(saved,0x4109f718ULL,0x5281aa41u,0x14000000u);
 restore_insn(saved,0x410a0434ULL,0x5281a954u,0x14000000u);
 restore_insn(saved,0x40707028ULL,0x5281a948u,0x14000000u);
 native_grid_unhook();
 (void)hooks(-1);
}
void c201_clear_stale_hooks(void){clear_hooks(NULL);}
static void c201_shutdown_unhook(void){
 if(__atomic_exchange_n(&STATE->shutdown_unhooked,1,__ATOMIC_ACQ_REL))return;
 STATE->overlay_liveview=0;
 STATE->nor_overlay=0;
 STATE->ble.scan_wanted=0;
 STATE->ble.adv_wanted=0;
 grid_adapter_t *g=__atomic_load_n(&STATE->grid,__ATOMIC_ACQUIRE);
 if(g)__atomic_store_n(&g->published,0,__ATOMIC_RELEASE);
 (void)ptp_register_handler(0,0,NULL,NULL);
 STATE->saved_grid=g;STATE->saved_resident=resident_state();
 STATE->saved_trace=OG_TRACE_RING_SLOT;
 STATE->saved_trace_config=*(volatile uint32_t *)0xa165bf020ULL;
 STATE->saved_words.count=0;
 clear_hooks(&STATE->saved_words);
}

#define ACTION_SITE 0x40327698ULL
static int body_running(void){return resume_running(SYSCTRL_STATE,SYSCTRL_SHUTDOWN_PENDING,SYSCTRL_POWER_DOWN_DONE);}
static void rearm_words(int action){
 const resume_words_t *s=&STATE->saved_words;
 for(uint32_t i=0;i<s->count;i++){
  uintptr_t a=s->item[i].address;
  if((a==ACTION_SITE)!=action)continue;
  *(uint32_t *)(a+DELTA)=s->item[i].word;
  z63_c201_cache_sync_exec((void *)(a+DELTA),4);
 }
 __asm__ volatile("dsb ish\n ic ialluis\n dsb ish\n isb":::"memory");
}
/* BLE and PTP stay closed: their peers saw the shutdown, and no bundled
 * module uses them. */
static void c201_resume(void){
 rearm_words(0);
 OG_TRACE_RING_SLOT=STATE->saved_trace;
 *(volatile uint32_t *)0xa165bf020ULL=STATE->saved_trace_config;
 grid_adapter_t *g=STATE->saved_grid;
 if(g){
  __atomic_store_n(&STATE->grid,g,__ATOMIC_RELEASE);
  (void)native_grid_hooks(1);
  __atomic_store_n(&g->published,1,__ATOMIC_RELEASE);
 }
 if(STATE->published)(void)hooks(1);
 relink_my_menu(STATE->saved_resident);
 /* The poll hook goes last. From then on it can withdraw everything again. */
 __atomic_store_n(&STATE->shutdown_unhooked,0,__ATOMIC_RELEASE);
 rearm_words(1);
 /* A new power-down may already have stopped the polling task. */
 if(!body_running())c201_shutdown_unhook();
}
/* The withdrawn poll hook cannot notice a cancelled power-down, so a task of
 * our own does. It patches nothing in stock code and ends with the session. */
static void resume_watch(void *unused){
 (void)unused;
 uint64_t since=0;
 while(!((int32_t (*)(uint32_t))0x4018ddc8ULL)(100))
  if(resume_due(__atomic_load_n(&STATE->shutdown_unhooked,__ATOMIC_ACQUIRE),body_running(),ble_uptime_ms(),&since)){
   since=0;c201_resume();
  }
}
typedef struct {
 uint32_t attributes,reserved;uintptr_t context,entry;uint32_t priority,reserved2;
 uint64_t stack_bytes;uintptr_t stack;uint32_t processor,affinity;
} native_task_t;
_Static_assert(sizeof(native_task_t)==56,"stock task ABI");
enum {RESUME_STACK=16384};
static void resume_start(void){
 if(STATE->resume_task)return;
 void *memory=ALLOC(RESUME_STACK+15,0);if(!memory)return;
 const native_task_t task={.entry=(uintptr_t)resume_watch,.priority=20,.stack_bytes=RESUME_STACK,
  .stack=((uintptr_t)memory+15)&~(uintptr_t)15,.processor=1,.affinity=UINT32_MAX};
 int32_t id=((int32_t (*)(const native_task_t *))0x4018afb8ULL)(&task);
 if(id<1){FREE(memory);return;}
 STATE->resume_task=(uint32_t)id;
 (void)((int32_t (*)(int32_t))0x4018b53cULL)(id);
}
