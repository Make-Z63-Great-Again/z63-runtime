#include "qr_scan.h"
#include "../common/zmod_draw.h"
#include "quirc/quirc_internal.h"
#ifndef Z63_QR_WIFI_PROMPT
#ifdef Z63_WIFI_HOST_TEST
#define Z63_QR_WIFI_PROMPT 1
#else
#define Z63_QR_WIFI_PROMPT 0
#endif
#endif
#include "../common/wifi_session.h"
#include "wifi_qr.inc"
#define QR_W 480u
#define QR_H 360u
#define QR_POLL_MS 200u
#define QR_BANNER_H 54u
static struct {
    z63_api_t api;
#if Z63_QR_WIFI_PROMPT
    z63_status_t (*native_list_is_open)(uint32_t, uint32_t *);
#endif
    z63_menu_item_t menu;
    uint32_t initialized, enabled, shown, scans, decoded;
    uint32_t miss_frames;
    char result[512];
    uint64_t fingerprint;
    uint32_t have_fingerprint, decode_cooldown, banner_dirty;
    struct quirc q;
    struct quirc_flood_fill_vars flood[QR_H*2];
    uint8_t *image;
#if Z63_QR_WIFI_PROMPT
    qr_wifi_t *wifi;
#endif
} module;
static const char *const choices[]={"关闭","开启"};

static int decode(uint8_t *luma,uint32_t w,uint32_t h,char *out,size_t cap,int *complete)
{
    if(!luma||!out||cap<2||w<21||h<21||w>QR_W||h>QR_H)return 0;
    out[0]=0;
    struct quirc *q=&module.q;
    zmod_memzero(q,sizeof(*q));
    q->w=(int)w;q->h=(int)h;q->image=luma;q->pixels=luma;
    q->flood_fill_vars=module.flood;q->num_flood_fill_vars=QR_H*2;
    quirc_begin(q,NULL,NULL);quirc_end(q);
    for(int i=0;i<q->num_grids;i++){
        struct quirc_code code;
        struct quirc_data data;
        quirc_extract(q,i,&code);
        if(quirc_decode(&code,&data)!=QUIRC_SUCCESS)continue;
        if(data.payload_len<=0)continue;
        size_t n=(size_t)data.payload_len;
        *complete=n<cap;
        if(n>=cap)n=cap-1;
        for(size_t j=0;j<n;j++)if(!data.payload[j])*complete=0;
        for(size_t j=0;j<n;j++)out[j]=(char)data.payload[j];
        out[n]=0;return 1;
    }
    return 0;
}
int qr_scan_decode(uint8_t *luma,uint32_t w,uint32_t h,char *out,size_t cap)
{
    int complete;
    return decode(luma,w,h,out,cap,&complete);
}

#if Z63_QR_WIFI_PROMPT
static int read_wifi(wifi_session_t *session)
{
    return module.api.ram_table_read(WIFI_SESSION_ID, 0, session, sizeof(*session)) == Z63_OK &&
           session->version == WIFI_SESSION_VERSION;
}

static void finish_prompt(int connect)
{
    qr_wifi_t *wifi = module.wifi;
    if (!wifi || !wifi->waiting) return;
    if (connect) {
        wifi_session_t old;
        if (read_wifi(&old) && !old.pending) {
            wifi_session_t next;
            zmod_memcpy(&next, &old, sizeof(next));
            next.pending = 1;
            zmod_memcpy(&next.request, &wifi->pending, sizeof(next.request));
            (void)module.api.ram_table_write(WIFI_SESSION_ID, 0, &old, &next, sizeof(next));
        }
    } else {
        zmod_memcpy(&wifi->declined[wifi->next], &wifi->pending, sizeof(wifi->pending));
        wifi->next = (wifi->next + 1) % QR_WIFI_DECLINES;
        if (wifi->count < QR_WIFI_DECLINES) wifi->count++;
    }
    wifi->waiting = wifi->seen = 0;
    zmod_memzero(&wifi->pending, sizeof(wifi->pending));
}

static void select_wifi(uint32_t row, void *ctx)
{
    (void)ctx;
    finish_prompt(row == 0);
}

static int prompt_in_progress(void)
{
    qr_wifi_t *wifi = module.wifi;
    if (!wifi || !wifi->waiting) return 0;
    uint32_t open = 0;
    if (module.native_list_is_open(QR_WIFI_LIST, &open) == Z63_OK && open) {
        wifi->seen = 1;
        return 1;
    }
    if (wifi->seen) {
        finish_prompt(0);
        return 0;
    }
    if (++wifi->waiting < 6) return 1;
    /* A rejected transition is not a user's decision. */
    wifi->waiting = 0;
    zmod_memzero(&wifi->pending, sizeof(wifi->pending));
    return 0;
}

static void maybe_prompt_wifi(const char *text)
{
    const z63_api_t *api = &module.api;
    if (!(api->caps & ZMOD_CAP_RAM_TABLE) || !api->ram_table_read || !api->ram_table_write ||
        !api->native_list_register || !api->native_list_open || !module.native_list_is_open) return;

    wifi_profile_t profile;
    wifi_session_t session;
    if (!qr_wifi_parse(text, &profile) || !read_wifi(&session) || session.pending) return;
    if (session.status.state != Z63_WIFI_IDLE && same_network(&session.active, &profile)) return;

    if (!module.wifi) {
        module.wifi = api->alloc_rw(sizeof(*module.wifi), 16);
        if (!module.wifi) return;
        zmod_memzero(module.wifi, sizeof(*module.wifi));
    }
    qr_wifi_t *wifi = module.wifi;
    for (unsigned i = 0; i < wifi->count; i++)
        if (same_network(&wifi->declined[i], &profile)) return;

    char title[112];
    wifi_ssid_label(title, "连接 ", profile.ssid);
    const char *labels[] = {"连接", "不连接"};
    const z63_native_list_registration_t list = {
        sizeof(list), QR_WIFI_LIST, title, labels, 2, select_wifi, &module
    };
    if (api->native_list_register(&list) != Z63_OK) return;
    zmod_memcpy(&wifi->pending, &profile, sizeof(profile));
    wifi->waiting = 1;
    if (api->native_list_open(QR_WIFI_LIST) != Z63_OK) {
        wifi->waiting = 0;
        zmod_memzero(&wifi->pending, sizeof(wifi->pending));
    } else {
        (void)module.native_list_is_open(QR_WIFI_LIST, &wifi->seen);
    }
}
#endif

static void clear(void)
{
    module.have_fingerprint=0;
    module.decode_cooldown=0;
    module.banner_dirty=0;
    module.miss_frames=0;
    if(module.shown){
        (void)module.api.overlay_get_fb(NULL);
        module.shown=0;
    }
}
static void banner(void)
{
    z63_fb_info_t fb;
    if(module.api.overlay_get_fb(&fb)!=Z63_OK||!zmod_fb_valid(&fb)||fb.width<48||fb.height<64)return;
    /* Clear the banner band before redrawing so a narrower badge leaves no artifacts;
     * clear rows below QR_BANNER_H only on initial acquisition. */
    zmod_memzero(fb.pixels,(size_t)QR_BANNER_H*fb.stride_bytes);
    if(!module.shown)
        zmod_memzero((uint8_t *)fb.pixels+(size_t)QR_BANNER_H*fb.stride_bytes,
                     (size_t)(fb.height-QR_BANNER_H)*fb.stride_bytes);
    const uint32_t pad_x=12u,pad_y=10u;
    uint32_t max_w=fb.width<460u?fb.width:460u;
    uint32_t max_cols=max_w>pad_x*2u?(max_w-pad_x*2u)/12u:1u;
    if(max_cols>36u)max_cols=36u;
    char lines[2][40];
    uint32_t len[2]={0,0};
    unsigned row=0;
    int truncated=0;
    const char *hdr="QR: ";
    for(unsigned i=0;hdr[i]&&len[0]<max_cols;i++)lines[0][len[0]++]=hdr[i];
    for(size_t i=0;i<sizeof(module.result)&&module.result[i];i++){
        unsigned char c=(unsigned char)module.result[i];
        if(c=='\n'){
            if(row==0u){row=1u;continue;}
            truncated=module.result[i+1]!=0;break;
        }
        if(len[row]>=max_cols){
            if(row==0u){row=1u;}
            else{truncated=1;break;}
        }
        lines[row][len[row]++]=(c>=32&&c<=126)?(char)c:'?';
    }
    if(truncated&&max_cols>=3u){
        uint32_t base=len[1]>=3u?len[1]-3u:0u;
        lines[1][base]='.';lines[1][base+1u]='.';lines[1][base+2u]='.';
        len[1]=base+3u;
    }
    uint32_t n_lines=(len[1]>0u)?2u:1u;
    uint32_t max_len=len[0];
    if(n_lines==2u&&len[1]>max_len)max_len=len[1];
    uint32_t pill_w=pad_x*2u+(max_len?max_len*12u-2u:0u);
    if(pill_w&1u)pill_w++;
    if(pill_w>fb.width)pill_w=fb.width&~1u;
    uint32_t pill_h=pad_y*2u+(n_lines==1u?14u:32u);
    for(uint32_t y=0;y<pill_h;y++){
        uint8_t *pixel=fb.pixels+(size_t)y*fb.stride_bytes;
        for(uint32_t x=0;x<pill_w;x++,pixel+=4){
            int border=(y==0||y+1u==pill_h||x==0||x+1u==pill_w);
            if(border){pixel[0]=pixel[1]=pixel[2]=220;pixel[3]=180;}
            else{pixel[0]=pixel[1]=pixel[2]=16;pixel[3]=145;}
        }
    }
    for(uint32_t r=0;r<n_lines;r++){
        for(uint32_t c=0;c<len[r];c++){
            zmod_fb_draw_char(&fb,(int)(pad_x+c*12u),(int)(pad_y+r*18u),
                              lines[r][c],zmod_rgba(255,255,255,255),2);
        }
    }
    if(module.api.overlay_commit()==Z63_OK){
        module.shown=1;
        module.banner_dirty=0;
    }
}
/* Hash all pixels in word-sized groups so small changes cannot fall between
 * sample points. quirc modifies the luma buffer, so fingerprint it first. */
static uint64_t luma_fingerprint(const uint8_t *pixels,uint32_t w,uint32_t h)
{
    uint64_t hash=((uint64_t)w<<32)|h;
    size_t n=(size_t)w*h;
    for(;n>=sizeof(uint32_t);n-=sizeof(uint32_t),pixels+=sizeof(uint32_t)){
        uint32_t word;
        zmod_memcpy(&word,pixels,sizeof(word));
        hash=(hash^word)*1099511628211ULL;
    }
    while(n--)hash=(hash^*pixels++)*1099511628211ULL;
    return hash;
}
static void tick(void *ctx)
{
    (void)ctx;
#if Z63_QR_WIFI_PROMPT
    if(!module.enabled||prompt_in_progress())return;
#else
    if(!module.enabled)return;
#endif
    uint32_t w,h;
    z63_status_t status=module.api.liveview_read_luma(module.image,QR_W,QR_H,&w,&h);
    if(status==Z63_ERR_BUSY)return; /* The producer rotated its buffer. */
    if(status!=Z63_OK||w<21||h<21||w>QR_W||h>QR_H){clear();return;}
    /* Leave an intervening poll for native UI work on continuously moving input. */
    if(module.decode_cooldown)module.decode_cooldown--;
    else {
        uint64_t fingerprint=luma_fingerprint(module.image,w,h);
        if(!module.have_fingerprint||fingerprint!=module.fingerprint){
            char result[sizeof(module.result)];
            module.fingerprint=fingerprint;
            module.have_fingerprint=1;
            module.decode_cooldown=1;
            module.scans++;
            int complete;
            if(decode(module.image,w,h,result,sizeof(result),&complete)){
                module.decoded++;
                module.miss_frames=0;
                if(!module.shown||zmod_strcmp(result,module.result)){
                    zmod_memcpy(module.result,result,zmod_strlen(result)+1);
                    module.banner_dirty=1;
                    if(module.api.log_write)(void)module.api.log_write(1u,"qr_scan",result);
                }
#if Z63_QR_WIFI_PROMPT
                if(complete)maybe_prompt_wifi(result);
#else
                (void)complete;
#endif
            } else if(module.shown&&++module.miss_frames>=4u){
                clear();
                module.result[0]=0;
            }
        }
    }
#if Z63_QR_WIFI_PROMPT
    if(module.banner_dirty&&(!module.wifi||!module.wifi->waiting))banner();
#else
    if(module.banner_dirty)banner();
#endif
}
static void change(uint32_t value,void *ctx)
{
    (void)ctx;
    if(value>1||!module.initialized)return;
    module.enabled=value;module.menu.current_value=value;
    if(!value){clear();module.result[0]=0;}
    (void)module.api.menu_register_item(&module.menu);
}
int qr_scan_entry(const z63_api_t *api,const z63_mod_ctx_t *ctx)
{
    if(ctx&&(ctx->flags&Z63_MOD_FLAG_UNLOAD)){
        if(!module.initialized)return Z63_OK;
        module.enabled=0;
        z63_status_t st=module.api.task_poll_register(NULL,&module,0);
        if(st)return st;
        clear();
#if Z63_QR_WIFI_PROMPT
        if(module.wifi){
            zmod_memzero(module.wifi,sizeof(*module.wifi));
            module.api.free_rw(module.wifi);
            module.wifi=NULL;
        }
#endif
        module.api.free_rw(module.image);module.image=NULL;module.initialized=0;return Z63_OK;
    }
    if(!api||api->abi_version!=ZMOD_ABI_VERSION_1||
       api->struct_size<offsetof(z63_api_t,task_poll_register)+sizeof(api->task_poll_register))return Z63_ERR_UNSUPPORTED;
    if((api->caps&(ZMOD_CAP_UI_MENU|ZMOD_CAP_OVERLAY|ZMOD_CAP_MEM))!=(ZMOD_CAP_UI_MENU|ZMOD_CAP_OVERLAY|ZMOD_CAP_MEM))return Z63_ERR_DENIED;
    if(!api->alloc_rw||!api->free_rw||!api->liveview_read_luma||!api->task_poll_register||
       !api->overlay_get_fb||!api->overlay_commit||!api->menu_register_item)return Z63_ERR_UNAVAILABLE;
    if(module.initialized)return Z63_ERR_BUSY;
    zmod_memzero(&module,sizeof(module));zmod_memcpy(&module.api,api,api->struct_size<sizeof(*api)?api->struct_size:sizeof(*api));
#if Z63_QR_WIFI_PROMPT
    const z63_api_extended_t *extended=(const void *)api;
    if(api->struct_size>=offsetof(z63_api_extended_t,native_list_is_open)+sizeof(extended->native_list_is_open))
        module.native_list_is_open=extended->native_list_is_open;
#endif
    module.image=api->alloc_rw(QR_W*QR_H,16);
    if(!module.image)return Z63_ERR_NOMEM;
    module.menu=(z63_menu_item_t){"qr_scan.enabled","QR 扫码",2,0,choices,change,&module};
    z63_status_t st=api->task_poll_register(tick,&module,QR_POLL_MS);
    if(st){api->free_rw(module.image);module.image=NULL;return st;}
    st=api->menu_register_item(&module.menu);
    if(st){(void)api->task_poll_register(NULL,&module,0);api->free_rw(module.image);module.image=NULL;return st;}
    module.initialized=1;return Z63_OK;
}
int zmod_entry(const z63_api_t *api,const z63_mod_ctx_t *ctx){return qr_scan_entry(api,ctx);}
