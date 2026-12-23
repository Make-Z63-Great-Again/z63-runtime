/* Native framing mechanism; ordering, labels and extension eligibility arrive
 * from the resident provider. Native constants below identify stock resources. */
static const struct {uint32_t menu,property;uintptr_t rows,events,populate,select;unsigned count;} native_grid_binding[]={
 {0x1d8,0x2001801,0x43b5513c,0x43b55218,0x40545230,0x4054dfdc,5},
 {0x230,0x2001869,0x43b68934,0x43b68a68,0x4054a4f4,0x4055413c,7}
};
static unsigned native_grid_mode(void){return *(const volatile uint8_t *)0xa0343bdb0ULL!=0;}
static uint32_t native_grid_selected(unsigned mode){
 grid_adapter_t *g=__atomic_load_n(&STATE->grid,__ATOMIC_ACQUIRE);if(!g||!__atomic_load_n(&g->published,__ATOMIC_ACQUIRE))return UINT32_MAX;
 return g->registration.get_selected(mode);
}
static int native_grid_extension(unsigned mode,uint32_t value){
 grid_adapter_t *g=STATE->grid;
 return g&&value<g->registration.count&&g->source[mode][value]==UINT32_MAX;
}
static uint32_t native_grid_property(uint32_t id){
 unsigned mode=native_grid_mode();uint32_t value=native_grid_selected(mode);
 if(id==native_grid_binding[mode].property&&native_grid_extension(mode,value))return value;
 return ((uint32_t (*)(uint32_t))0x403ffcd0ULL)(id);
}
static void native_grid_write(uint32_t id,uint32_t value){
 grid_adapter_t *g=STATE->grid;
 if(!g)return;
 for(unsigned mode=0;mode<2;mode++)if(id==native_grid_binding[mode].property){
  /* Never pass an extension enum into the persistent OEM property setter. */
  if(value>=g->registration.count||g->source[mode][value]==UINT32_MAX)return;
  ((void (*)(uint32_t,uint32_t))0x403ffcd4ULL)(id,value);return;
 }
}
static void native_grid_parent(unsigned mode,uint32_t enc,const char *stock,uint32_t resource,uint32_t font,void *widget){
 uint32_t value=native_grid_selected(mode);
 const char *text=native_grid_extension(mode,value)?STATE->grid->labels[value]:stock;
 ((void (*)(uint32_t,const char *,uint32_t,uint32_t,void *))0x40399624ULL)(enc,text,resource,font,widget);
}
static void native_grid_photo_parent(uint32_t e,const char *s,uint32_t r,uint32_t f,void *w){native_grid_parent(0,e,s,r,f,w);}
static void native_grid_video_parent(uint32_t e,const char *s,uint32_t r,uint32_t f,void *w){native_grid_parent(1,e,s,r,f,w);}
static int native_grid_cursor(void *menu,unsigned *mode){
 uint32_t id=*(uint16_t *)((uint8_t *)menu+2);
 if(id!=native_grid_binding[0].menu&&id!=native_grid_binding[1].menu)return -1;
 *mode=id==native_grid_binding[1].menu;
 return *(uint16_t *)((uint8_t *)menu+0x32)+*(uint16_t *)((uint8_t *)menu+0x58);
}
static void native_grid_image(void *menu,void *widget){
 static const uint16_t resources[]={0x12ee,0x12f0,0x12eb,0x12e9,0x12ed,0x12ec,0x12ea,0x12ef,0x12f1};
 unsigned mode=0;int index=native_grid_cursor(menu,&mode);
 if(index>=0&&native_grid_extension(mode,(unsigned)index)){
  uint32_t kind=STATE->grid->preview[index];
  if(kind<sizeof(resources)/sizeof(*resources))((void (*)(void *,uint32_t))0x4040a1acULL)(widget,resources[kind]);
 }else ((void (*)(void *,void *))0x40545300ULL)(menu,widget);
}
static void native_grid_title(void *menu,uint32_t widget_id){
 static const uint16_t resources[]={0x747,0x748,0x784,0x785,0x749,0x786,0x74a,0x74b,0x787};
 unsigned mode=0;int index=native_grid_cursor(menu,&mode);
 if(index>=0&&native_grid_extension(mode,(unsigned)index)){
  void *widget=((void *(*)(uint32_t,void *))0x403ada94ULL)(widget_id,(uint8_t *)menu+0x18);
  uint32_t kind=STATE->grid->preview[index];
  if(widget&&kind<sizeof(resources)/sizeof(*resources))((void (*)(void *,uint32_t))0x4040a1acULL)(widget,resources[kind]);
 }else ((void (*)(void *,uint32_t))0x40545378ULL)(menu,widget_id);
}
static void *native_grid_video_row(void *list,uint32_t kind,uint32_t index){
 grid_adapter_t *g=STATE->grid;
 if(g&&g->published&&index==native_grid_binding[1].count-1)
  for(unsigned i=0;i<g->registration.count;i++)if(g->source[1][i]==index){index=i;break;}
 return ((void *(*)(void *,uint32_t,uint32_t))0x403a91e0ULL)(list,kind,index);
}
static void native_grid_activate(void *event){
 void *menu=*(void **)event;unsigned mode=0;int value=native_grid_cursor(menu,&mode);
 grid_adapter_t *g=STATE->grid;if(!g||value<0||(unsigned)value>=g->registration.count)return;
 z63_menu_item_t item=STATE->menu[g->menu_index[mode]];
 item.on_change((unsigned)value,item.user_ctx);
 if(native_grid_selected(mode)!=(unsigned)value)return;
 if(g->source[mode][value]!=UINT32_MAX)((void (*)(void *))g->stock_select[mode])(event);
}
static void native_grid_populate(void *menu){
 unsigned mode=*(uint16_t *)((uint8_t *)menu+2)==native_grid_binding[1].menu;
 grid_adapter_t *g=STATE->grid;
 ((void (*)(void *))g->stock_populate[mode])(menu);
 for(unsigned i=0;i<g->registration.count;i++){
  /* The last stock Video row owns a dynamic string and its destructor. */
  if(mode&&g->source[mode][i]==native_grid_binding[mode].count-1)continue;
  native_list_row(menu,i,g->lists[mode].labels[i],0);
  void *list=*(void **)((uint8_t *)menu+0x48);
  void *row=((void *(*)(void *,uint32_t,uint32_t))0x403a91e0ULL)(list,1,i);
  if(row)((void (*)(void *,uint32_t))0x40409f64ULL)(row,0);
 }
 uint32_t value=native_grid_selected(mode);
 if(value<g->registration.count){
  for(unsigned i=0;i<g->registration.count;i++)((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,g->widgets[mode][i],0);
  ((void (*)(void *,uint32_t))0x403c0f8cULL)(menu,g->widgets[mode][value]);
  ((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,g->widgets[mode][value],1);
 }
}
static z63_status_t native_grid_register(const z63_grid_ui_registration_t *r){
 if(STATE->grid||!r||r->struct_size!=sizeof(*r)||!r->get_selected||!r->labels||!r->preview_kind||!r->stock_rows[0]||!r->stock_rows[1]||!r->count||r->count>32)return Z63_ERR_INVALID;
 grid_adapter_t *g=ALLOC(sizeof(*g),0);if(!g)return Z63_ERR_NOMEM;memset(g,0,sizeof(*g));g->registration=*r;
 for(unsigned mode=0;mode<2;mode++){
  unsigned m;for(m=0;m<STATE->menu_count;m++)if(equal(STATE->menu_ids[m],r->menu_ids[mode]))break;
  if(m==STATE->menu_count){FREE(g);return Z63_ERR_INVALID;}g->menu_index[mode]=m;
  for(unsigned i=0;i<r->count;i++){
   uint32_t source=r->stock_rows[mode][i];
   if(source!=UINT32_MAX&&source>=native_grid_binding[mode].count){FREE(g);return Z63_ERR_INVALID;}
   g->source[mode][i]=source;
   if(!native_utf16(g->lists[mode].labels[i],r->labels[i],96)||!string_copy(g->labels[i],r->labels[i],96)){FREE(g);return Z63_ERR_INVALID;}
   if(r->preview_kind[i]>=9){FREE(g);return Z63_ERR_INVALID;}g->preview[i]=r->preview_kind[i];
  }
 }
 g->registration.labels=NULL;g->registration.stock_rows[0]=g->source[0];g->registration.stock_rows[1]=g->source[1];g->registration.preview_kind=g->preview;
 __atomic_store_n(&STATE->grid,g,__ATOMIC_RELEASE);return Z63_OK;
}
static int native_grid_hooks(int install){
 struct {uintptr_t address,original,target;int link;} h[]={
 {0x404388bc,0x403ffcd0,0,1},{0x40438eac,0x403ffcd0,0,1},
 {0x4054e040,0x403ffcd4,0,0},{0x405541a0,0x403ffcd4,0,0},
 {0x4053e464,0x40399624,0,1},{0x40541218,0x40399624,0,1},
 {0x4054a56c,0x403a91e0,0,1},
 {0x405452e8,0x40545300,0,1},{0x4054a5f8,0x40545300,0,1},
 {0x4054e0cc,0x40545300,0,1},{0x4055182c,0x40545300,0,1},
 {0x40551994,0x40545300,0,1},{0x4055422c,0x40545300,0,1},
 {0x405452fc,0x40545378,0,0},{0x4054a60c,0x40545378,0,0},
 {0x4054e0d8,0x40545378,0,1},{0x40551838,0x40545378,0,1},
 {0x405519a0,0x40545378,0,1},{0x40554238,0x40545378,0,1}};
 h[0].target=(uintptr_t)native_grid_property;
 h[1].target=(uintptr_t)native_grid_property;
 h[2].target=(uintptr_t)native_grid_write;
 h[3].target=(uintptr_t)native_grid_write;
 h[4].target=(uintptr_t)native_grid_photo_parent;
 h[5].target=(uintptr_t)native_grid_video_parent;
 h[6].target=(uintptr_t)native_grid_video_row;
 h[7].target=(uintptr_t)native_grid_image;
 h[8].target=(uintptr_t)native_grid_image;
 h[9].target=(uintptr_t)native_grid_image;
 h[10].target=(uintptr_t)native_grid_image;
 h[11].target=(uintptr_t)native_grid_image;
 h[12].target=(uintptr_t)native_grid_image;
 h[13].target=(uintptr_t)native_grid_title;
 h[14].target=(uintptr_t)native_grid_title;
 h[15].target=(uintptr_t)native_grid_title;
 h[16].target=(uintptr_t)native_grid_title;
 h[17].target=(uintptr_t)native_grid_title;
 h[18].target=(uintptr_t)native_grid_title;
 for(unsigned i=0;i<sizeof(h)/sizeof(*h);i++){
  uint32_t op=h[i].link?0x94000000:0x14000000;
  uint32_t before=op|(((h[i].original-h[i].address)/4)&0x3ffffff);
  uint32_t after=op|(((h[i].target-h[i].address)/4)&0x3ffffff);
  if(install<0){
   uint32_t cur=*(const uint32_t *)h[i].address;
   if(cur!=before&&(cur&0xfc000000u)==op){*(uint32_t *)(h[i].address+DELTA)=before;z63_c201_cache_sync_exec((void *)(h[i].address+DELTA),4);}
  }else if(!install){uint32_t cur=*(const uint32_t *)h[i].address;if(cur!=before&&cur!=after)return 0;}
  else if(*(const uint32_t *)h[i].address!=after){*(uint32_t *)(h[i].address+DELTA)=after;z63_c201_cache_sync_exec((void *)(h[i].address+DELTA),4);}
 }return 1;
}
static void native_grid_unhook(void){
 if(STATE->magic==0x53565250){
  grid_adapter_t *g=__atomic_load_n(&STATE->grid,__ATOMIC_ACQUIRE);
  if(g&&ram_ptr_ok(g)&&__atomic_load_n(&g->published,__ATOMIC_ACQUIRE)){
   for(unsigned mode=0;mode<2;mode++){
    uint8_t *menu=native_menu(native_grid_binding[mode].menu);
    uint8_t *desc=menu?*(uint8_t **)(menu+0x50):NULL;
    if(menu&&desc){
     if(stock_ptr_ok(g->stock_callbacks[mode]))
      *(const void **)(menu+0x28)=g->stock_callbacks[mode];
     *(const void **)(desc+0x10)=(const void *)native_grid_binding[mode].rows;
     *(const void **)(desc+0x18)=(const void *)native_grid_binding[mode].events;
     *(uint16_t *)(desc+0x20)=(uint16_t)native_grid_binding[mode].count;
    }
   }
   __atomic_store_n(&g->published,0,__ATOMIC_RELEASE);
  }
 }
 (void)native_grid_hooks(-1);
}
static int native_grid_publish(void){
 grid_adapter_t *g=STATE->grid;if(!native_grid_hooks(0))return 0;
 for(unsigned mode=0;mode<2;mode++){
  uint8_t *menu=native_menu(native_grid_binding[mode].menu);uint8_t *desc=*(uint8_t **)(menu+0x50);
  const uint8_t *rows=*(const uint8_t **)(desc+0x10);
  const native_event_t *const *events=*(const native_event_t *const **)(desc+0x18);
  const uintptr_t *callbacks=*(const uintptr_t **)(menu+0x28);
  if((uintptr_t)rows!=native_grid_binding[mode].rows||(uintptr_t)events!=native_grid_binding[mode].events||*(uint16_t *)(desc+0x20)!=native_grid_binding[mode].count||callbacks[0]!=native_grid_binding[mode].populate)return 0;
  native_list_t *list=&g->lists[mode];
  for(unsigned i=0;i<g->registration.count;i++){
   unsigned source=g->source[mode][i]==UINT32_MAX?0:g->source[mode][i];
   memcpy(list->rows[i],rows+source*0x2c,0x2c);
   if(g->source[mode][i]==UINT32_MAX)*(uint32_t *)(list->rows[i]+0x18)=0x3f00+mode*32+i;
   g->widgets[mode][i]=*(uint32_t *)(list->rows[i]+0x18);
   memcpy(list->actions[i],events[source],sizeof(list->actions[i]));
   for(unsigned j=0;j<16;j++)if(list->actions[i][j].callback==native_grid_binding[mode].select)list->actions[i][j].callback=(uintptr_t)native_grid_activate;
   list->events[i]=list->actions[i];
  }
  memcpy(list->callbacks,callbacks,sizeof(list->callbacks));list->callbacks[0]=(uintptr_t)native_grid_populate;
  g->stock_callbacks[mode]=callbacks;
  g->stock_populate[mode]=callbacks[0];g->stock_select[mode]=native_grid_binding[mode].select;
 }
 native_grid_hooks(1);
 for(unsigned mode=0;mode<2;mode++){
  uint8_t *menu=native_menu(native_grid_binding[mode].menu);uint8_t *desc=*(uint8_t **)(menu+0x50);native_list_t *list=&g->lists[mode];
  *(void **)(menu+0x28)=list->callbacks;*(void **)(desc+0x10)=list->rows;*(void **)(desc+0x18)=list->events;*(uint16_t *)(desc+0x20)=g->registration.count;
  STATE->native_menu_target[g->menu_index[mode]]=native_grid_binding[mode].menu;
 }__atomic_store_n(&g->published,1,__ATOMIC_RELEASE);return 1;
}
