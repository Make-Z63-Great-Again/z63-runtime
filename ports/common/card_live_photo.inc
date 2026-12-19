/* Synthetic encoder protocol, paired with nikon-z63-live-photo.h.
 * The aperture belongs to QEMU. Hardware builds never probe it. */
#if Z63_LIVE_PHOTO_QEMU
#include "target_profile.h"
#define LP_MMIO ((volatile uint64_t *)0x15488000ULL)
#define LP_MAGIC 0x4c503301u
#define LP_PCM_MAGIC 0x4c503302u

typedef struct {
 uint64_t y, uv, hevc, jpeg;
 uint32_t w, h, ys, cs, out_w, out_h, frames, capacity;
 uint64_t pcm;
} lp_request_t;
_Static_assert(offsetof(lp_request_t,pcm)==64 && sizeof(lp_request_t)==72,
               "Diagnostic wire request");

static int lp_available(void){
 return diag_translate((uintptr_t)LP_MMIO,0)==(uintptr_t)LP_MMIO && LP_MMIO[0]==LP_MAGIC;
}
static z63_status_t lp_shutter(uint32_t *sequence){
 if(!sequence)return Z63_ERR_INVALID;
 if(!lp_available())return Z63_ERR_UNSUPPORTED;
 *sequence=LP_MMIO[1];
 return Z63_OK;
}
static z63_status_t lp_encode_pcm(uint32_t width,uint32_t height,uint32_t frames,
                                  void *hevc,void *jpeg,uint32_t capacity,void *pcm){
 if(!lp_available())return Z63_ERR_UNSUPPORTED;
 lp_request_t req={.hevc=diag_ram(hevc,capacity,1),.jpeg=diag_ram(jpeg,capacity,1),
  .out_w=width,.out_h=height,.frames=frames,.capacity=capacity};
 if(pcm){
  if(!frames||frames>Z63_CAPTURE_DIAG_FRAMES)return Z63_ERR_INVALID;
  if(LP_MMIO[3]!=LP_PCM_MAGIC)return Z63_ERR_UNSUPPORTED;
  req.pcm=diag_ram(pcm,Z63_CAPTURE_DIAG_PCM_BYTES(frames),1);
  if(!req.pcm)return Z63_ERR_INVALID;
 }
 uint64_t request=diag_ram(&req,pcm?sizeof(req):offsetof(lp_request_t,pcm),0);
 if(!request||!req.hevc||!req.jpeg)return Z63_ERR_INVALID;
 if(display_menu_open())return Z63_ERR_UNAVAILABLE;
 diag_nv12_t frame;
 if(!diag_nv12(&frame))return Z63_ERR_UNAVAILABLE;
 req.y=frame.y;req.uv=frame.uv;req.w=frame.w;req.h=frame.h;
 req.ys=frame.ys;req.cs=frame.cs;
 __asm__ volatile("dsb sy":::"memory");
 LP_MMIO[3]=request | (pcm ? 1u : 0u);
 __asm__ volatile("dsb sy":::"memory");
 return LP_MMIO[2]==1 ? Z63_OK : Z63_ERR_IO;
}

static z63_status_t lp_encode(uint32_t width,uint32_t height,uint32_t frames,
                              void *hevc,void *jpeg,uint32_t capacity){
 return lp_encode_pcm(width,height,frames,hevc,jpeg,capacity,NULL);
}

/* Narrow output namespace and fixed suffixes, through the same stock
 * FATFS entry points as the sandboxed file services. */
static int lp_path(char *path,uint32_t slot,uint32_t kind){
 if(slot>9999||kind>2)return 0;
 string_copy(path,"A:\\DCIM\\100Z63LP\\Z63_0000",39);
 for(unsigned i=0;i<4;i++,slot/=10)path[24-i]='0'+slot%10;
 const char *suffix=kind==0?".JPG":kind==1?".MOV":"_MP.JPG";
 return string_copy(path+25,suffix,14);
}
/* The stock FAT32 path validator rejects stems longer than eight characters.
 * exFAT accepts the full name. Keep the slot and _MP suffix in the fallback. */
#define LP_INVALID_NATIVE_NAME ((int32_t)0x80001001u)
static void lp_short_motion_path(char *path){
 for(unsigned i=18;i<30;i++)path[i]=path[i+3];
}
static int32_t lp_open(uint32_t slot,uint32_t kind,uint32_t write){
 char path[40];
 if(write>1||!lp_path(path,slot,kind))return Z63_ERR_INVALID;
 if(!lp_available())return Z63_ERR_UNSUPPORTED;
 if(write){
  (void)MKDIR("A:\\DCIM");
  (void)MKDIR("A:\\DCIM\\100Z63LP");
 }
 uint32_t flags=write?0x301:0;
 int32_t fd=OPEN(path,flags,0);
 if(kind==2&&fd==LP_INVALID_NATIVE_NAME){
  lp_short_motion_path(path);
  fd=OPEN(path,flags,0);
 }
 return fd;
}
static z63_status_t lp_remove(uint32_t slot,uint32_t kind){
 char path[40];
 if(!lp_path(path,slot,kind))return Z63_ERR_INVALID;
 if(!lp_available())return Z63_ERR_UNSUPPORTED;
 int32_t (*remove_file)(const char *)=(int32_t (*)(const char *))TARGET_CARD_REMOVE;
 int32_t rc=remove_file(path);
 if(kind==2&&rc==LP_INVALID_NATIVE_NAME){
  lp_short_motion_path(path);
  rc=remove_file(path);
 }
 return rc?Z63_ERR_IO:Z63_OK;
}
#endif
