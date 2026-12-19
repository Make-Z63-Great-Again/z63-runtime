#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qr_scan.h"
static z63_menu_item_t menu;
static void (*poll_callback)(void *);
static void *poll_ctx;
static unsigned reads,commits,clears;
static uint8_t pixels[320*80*4],positive[240*240];
static int use_positive;
static z63_status_t luma_status;
static void *allocate(size_t n,size_t a){(void)a;return malloc(n);}
static z63_status_t reg(const z63_menu_item_t *m){menu=*m;return Z63_OK;}
static z63_status_t periodic(void (*f)(void *),void *ctx,uint32_t ms){
 assert(!f||ms==200);poll_callback=f;poll_ctx=ctx;return Z63_OK;
}
static z63_status_t luma(uint8_t *p,uint32_t mw,uint32_t mh,uint32_t *w,uint32_t *h){
 (void)mw;(void)mh;reads++;
 if(luma_status!=Z63_OK)return luma_status;
 if(use_positive){*w=*h=240;memcpy(p,positive,sizeof(positive));}
 else {*w=*h=128;memset(p,127,128*128);}
 return Z63_OK;
}
static z63_status_t fb(z63_fb_info_t *out){
 if(!out){clears++;memset(pixels,0,sizeof(pixels));return Z63_OK;}
 *out=(z63_fb_info_t){pixels,320,80,1280,Z63_PIXFMT_RGBA8888};return Z63_OK;
}
static z63_status_t commit(void){commits++;return Z63_OK;}
int main(int argc,char **argv){
 z63_api_t api={.abi_version=1,.struct_size=sizeof(api),.caps=ZMOD_CAP_OVERLAY|ZMOD_CAP_UI_MENU|ZMOD_CAP_MEM,
 .alloc_rw=allocate,.free_rw=free,.menu_register_item=reg,.overlay_get_fb=fb,.overlay_commit=commit,.liveview_read_luma=luma,.task_poll_register=periodic};
 z63_mod_ctx_t ctx={.struct_size=sizeof(ctx)};
 api.struct_size=offsetof(z63_api_t,liveview_read_luma);
 assert(qr_scan_entry(&api,&ctx)==Z63_ERR_UNSUPPORTED);
 api.struct_size=sizeof(api);assert(qr_scan_entry(&api,&ctx)==Z63_OK);
 assert(menu.current_value==0&&!strcmp(menu.label,"QR 扫码"));
 poll_callback(poll_ctx);assert(reads==0&&commits==0);
 menu.on_change(1,menu.user_ctx);poll_callback(poll_ctx);assert(reads==1&&commits==0);
 menu.on_change(0,menu.user_ctx);poll_callback(poll_ctx);assert(reads==1);
 ctx.flags=Z63_MOD_FLAG_UNLOAD;assert(qr_scan_entry(&api,&ctx)==Z63_OK&&!poll_callback);
 assert(qr_scan_entry(&api,&ctx)==Z63_OK);
 /* Decode a fixture under ASan/UBSan too; lifecycle positive rendering tested
  * by the Python harness through the same callbacks below. */
 if(argc>=2){
  uint8_t image[240*240];char result[512];FILE *f=fopen(argv[1],"rb");assert(f);
  assert(fread(image,1,sizeof(image),f)==sizeof(image));fclose(f);
  memcpy(positive,image,sizeof(image));
  assert(qr_scan_decode(image,240,240,result,sizeof(result))==1);
  assert(!strcmp(result,"HELLO Z6III QR"));
  use_positive=1;ctx.flags=0;
  assert(qr_scan_entry(&api,&ctx)==Z63_OK);
  menu.on_change(1,menu.user_ctx);poll_callback(poll_ctx);
  assert(commits==1&&pixels[3]>0&&pixels[3]<220&&pixels[60*1280+3]==0);
  /* Static input and a changed frame carrying the same text leave the
   * canvas untouched. A rotating descriptor must also retain the banner. */
  pixels[60*1280+3]=123;
  for(unsigned i=0;i<4;i++)poll_callback(poll_ctx);
  positive[0]^=1;
  poll_callback(poll_ctx);
  assert(commits==1&&pixels[60*1280+3]==123);
  if(argc==3){
   f=fopen(argv[2],"rb");assert(f);
   assert(fread(positive,1,sizeof(positive),f)==sizeof(positive));fclose(f);
   poll_callback(poll_ctx);poll_callback(poll_ctx);
   assert(commits==2&&pixels[3]>0&&pixels[3]<220&&pixels[60*1280+3]==123);
  }
  unsigned expected=commits;
  luma_status=Z63_ERR_BUSY;poll_callback(poll_ctx);
  assert(clears==0&&commits==expected);
  luma_status=Z63_ERR_UNAVAILABLE;poll_callback(poll_ctx);
  assert(clears==1);
  luma_status=Z63_OK;poll_callback(poll_ctx);
  assert(commits==expected+1);
  menu.on_change(0,menu.user_ctx);assert(clears==2);
  menu.on_change(1,menu.user_ctx);poll_callback(poll_ctx);assert(commits==expected+2);
  ctx.flags=Z63_MOD_FLAG_UNLOAD;assert(qr_scan_entry(&api,&ctx)==Z63_OK);
  assert(clears==3&&!poll_callback);
 }
 puts("qr_scan host lifecycle passed");return 0;
}
