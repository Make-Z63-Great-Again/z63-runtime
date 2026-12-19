/* Generic stock list adapter. Menus, options and callbacks are module supplied. */
static unsigned native_utf16(uint16_t *out,const char *in,unsigned cap){
 unsigned n=0;if(!in)return 0;
 while(*in){uint32_t c=(uint8_t)*in++;unsigned tail=0;
  if(c>=0xc2&&c<=0xdf){c&=31;tail=1;}
  else if(c>=0xe0&&c<=0xef){c&=15;tail=2;}
  else if(c>=0xf0&&c<=0xf4){c&=7;tail=3;}
  else if(c>=0x80)return 0;
  for(unsigned i=0;i<tail;i++){uint32_t t=(uint8_t)*in++;if((t&0xc0)!=0x80)return 0;c=(c<<6)|(t&63);}
  if(c>0xffff||n+1>=cap)return 0;out[n++]=(uint16_t)c;
 }out[n]=0;return 1;
}
static void native_text(void *widget,const uint16_t *text){
 if(!widget)return;
 ((uint32_t (*)(void *,uint32_t,uint32_t))0x40331d04ULL)(widget,2,0x2e4);
 ((void (*)(void *))0x40337570ULL)(widget);
 uint8_t *cache=*(uint8_t **)((uint8_t *)widget+0x68);if(!cache)return;
 uint32_t n=0;while(text[n])n++;
 *(const uint16_t **)(cache+0x28)=text;*(const uint16_t **)(cache+0x80)=text;
 *(uint32_t *)(cache+0x30)=n*2;*(uint32_t *)(cache+0x34)=n*2;
}
static void native_list_row(void *menu,unsigned index,const uint16_t *text,int arrow){
 void *row=((void *(*)(void *,uint32_t))0x403c0960ULL)(menu,index);
 ((void (*)(void *,uint32_t,uint32_t))0x403c2f78ULL)(menu,index,0);
 native_text(row,text);if(row)*((uint8_t *)row+0x3c)=arrow?1:0;
}
static void native_list_noop(void *p){(void)p;}
static uint32_t native_list_available(void *p){(void)p;return 1;}
static void native_list_populate(void *menu){
 uint32_t id=*(uint16_t *)((uint8_t *)menu+2);
 unsigned index=id==NATIVE_ROOT_ID?NATIVE_MENU_CAPACITY:id-NATIVE_LIST_FIRST;
 native_list_t *list;
 if(id>=NATIVE_DYNAMIC_FIRST&&id<NATIVE_DYNAMIC_END){list=STATE->dynamic_lists[id-NATIVE_DYNAMIC_FIRST];index=NATIVE_MENU_CAPACITY+1;}
 else {if(index>NATIVE_MENU_CAPACITY||!STATE->lists[index])return;list=STATE->lists[index];}
 if(!list)return;
 if(index==NATIVE_MENU_CAPACITY){
  list->count=STATE->root_count;
  *(uint16_t *)(list->descriptor+0x20)=list->count;
  for(unsigned i=0;i<list->count;i++)native_list_row(menu,i,STATE->root_labels[i],STATE->root_arrow[i]);
 }else{
  for(unsigned i=0;i<list->count;i++)native_list_row(menu,i,list->labels[i],0);
  unsigned current=index<NATIVE_MENU_CAPACITY?STATE->menu[index].current_value:0;
  if(current<list->count){
   ((void (*)(void *,uint32_t))0x403c0f8cULL)(menu,0x3e4eu + current);
   ((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,0x3e4eu + current,1);
  }
 }
 void *header=((void *(*)(uint32_t,void *))0x403ada94ULL)(0x1485,(uint8_t *)menu+0x18);
 native_text(header,list->title);
}
static void native_list_activate(void *event){
 void *menu=*(void **)event;unsigned index=*(uint16_t *)((uint8_t *)menu+2)-NATIVE_LIST_FIRST;
 uint32_t id=*(uint16_t *)((uint8_t *)menu+2);
 if(id>=NATIVE_DYNAMIC_FIRST&&id<NATIVE_DYNAMIC_END){
  unsigned slot=id-NATIVE_DYNAMIC_FIRST;int row=native_selected(id);
  const z63_native_list_registration_t *r=&STATE->dynamic_registration[slot];
  if(row>=0&&(unsigned)row<r->count&&r->on_select)r->on_select((unsigned)row,r->user_ctx);
  return;
 }
 if(id==NATIVE_ROOT_ID){
  int row=native_selected(id);if(row>=0&&(unsigned)row<STATE->root_count&&STATE->root_arrow[row]){
   int m=STATE->root_map[row];if(m>=0&&(unsigned)m<STATE->menu_count){
    z63_menu_item_t item=STATE->menu[m];
    if(!item.on_change)return;
    if(!item.option_count)item.on_change(0,item.user_ctx);
    else ((uint32_t (*)(uint32_t,uint32_t))0x403be714ULL)(2,STATE->native_menu_target[m]?STATE->native_menu_target[m]:NATIVE_LIST_FIRST+m);
   }
  }return;
 }
 if(index>=STATE->menu_count)return;
 int selected=native_selected(NATIVE_LIST_FIRST+index);
 z63_menu_item_t item=STATE->menu[index];
 if(item.on_change&&selected>=0&&(item.option_count==0||(unsigned)selected<item.option_count))
  item.on_change(item.option_count?(unsigned)selected:0,item.user_ctx);
}
static void native_list_prepare(native_list_t *list,unsigned id,unsigned count,int parent){
 const uint8_t *stock=native_menu(0x3f7);
 memset(list->menu,0,sizeof(list->menu));
 *(uint16_t *)list->menu=2;*(uint16_t *)(list->menu+2)=id;
 *(void **)(list->menu+8)=*(void *const *)(stock+8);
 memcpy(list->descriptor,*(const void *const *)(stock+0x50),sizeof(list->descriptor));
 *(void **)(list->menu+0x50)=list->descriptor;
 *(void **)(list->descriptor+0x10)=list->rows;
 *(void **)(list->descriptor+0x18)=list->events;
 *(uint16_t *)(list->descriptor+0x20)=count;list->count=count;
 list->callbacks[0]=(uintptr_t)native_list_populate;
 list->callbacks[1]=(uintptr_t)native_list_noop;
 list->callbacks[2]=0x403c32c8;
 list->callbacks[3]=(uintptr_t)native_list_available;
 list->callbacks[4]=(uintptr_t)native_list_noop;
 *(void **)(list->menu+0x28)=list->callbacks;
 const native_event_t *source=*(const native_event_t *const *)0x43e37520ULL;
 for(unsigned i=0;i<count;i++){
  memcpy(list->rows[i],(const void *)((parent&&(id!=NATIVE_ROOT_ID||STATE->root_arrow[i]))?0x43d345d4ULL:0x43e37444ULL),0x2c);
  *(uint32_t *)list->rows[i]=0;*(uint32_t *)(list->rows[i]+4)=0xffff;
  *(uint32_t *)(list->rows[i]+0x18)=0x3e4eu + i;
  memcpy(list->actions[i],source,sizeof(list->actions[i]));
  for(unsigned j=0;j<16;j++){
   native_event_t *e=&list->actions[i][j];
   if(e->event==0x2b3||e->event==0x2b8||e->event==0x2cc||e->event==0x2db){
    e->callback=(uintptr_t)native_list_activate;e->predicate=0;
    e->target=parent?0x712:(id>=NATIVE_DYNAMIC_FIRST&&id<NATIVE_DYNAMIC_END?0x712:0x713);
   }
  }list->events[i]=list->actions[i];
 }
}
static int native_list_copy(unsigned index,const z63_menu_item_t *item){
 if(item->option_count>NATIVE_LIST_ROWS)return 0;
 native_list_t *list=STATE->lists[index];
 if(!list){list=ALLOC(sizeof(*list),0);if(!list)return 0;memset(list,0,sizeof(*list));STATE->lists[index]=list;}
 if(!native_utf16(list->title,item->label,112))return 0;
 for(unsigned i=0;i<item->option_count;i++)
  if(!item->option_labels||!native_utf16(list->labels[i],item->option_labels[i],112))return 0;
 if(!item->option_count)memcpy(list->labels[0],list->title,sizeof(list->title));
 native_list_prepare(list,NATIVE_LIST_FIRST+index,item->option_count?item->option_count:1,0);
 return 1;
}
__attribute__((noinline)) static void *native_list_resolve(uint32_t kind,uint32_t id){
 void *extension=native_enum_resolve(kind,id);if(extension)return extension;
 if(kind==2){
  if((uint16_t)id>=NATIVE_DYNAMIC_FIRST&&(uint16_t)id<NATIVE_DYNAMIC_END&&STATE->dynamic_lists[(uint16_t)id-NATIVE_DYNAMIC_FIRST])return STATE->dynamic_lists[(uint16_t)id-NATIVE_DYNAMIC_FIRST]->menu;
  if((uint16_t)id==NATIVE_ROOT_ID&&STATE->lists[NATIVE_MENU_CAPACITY])return STATE->lists[NATIVE_MENU_CAPACITY]->menu;
  unsigned index=(uint16_t)id-NATIVE_LIST_FIRST;
  if(index<STATE->menu_count&&STATE->lists[index])return STATE->lists[index]->menu;
 }
 if(kind>6)return NULL;
 return (void *)(((uintptr_t *)0xa03420d50ULL)[kind]+(uint16_t)id*0x60u);
}
static void native_root_rebuild(void){
 unsigned n=0,seen_vspec=0,seen_shutter=0,seen_grid=0;
 for(unsigned i=0;i<STATE->menu_count&&n<NATIVE_LIST_ROWS;i++){
  if(!STATE->menu[i].on_change)continue;
  uint32_t nt=STATE->native_menu_target[i];
  if(STATE->published&&i==STATE->video_menu&&!STATE->menu[i].option_count){
   native_utf16(STATE->root_labels[n],"Open Gate: 已加载",96);
   STATE->root_map[n]=(int8_t)i;STATE->root_arrow[n]=0;n++;continue;
  }
  if(equal(STATE->menu_ids[i],"heraw.native")){
   memcpy(STATE->root_labels[n],STATE->lists[i]->title,sizeof(STATE->root_labels[n]));
   STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;continue;
  }
  if(equal(STATE->menu_ids[i],"lang_switch.language")){
   native_utf16(STATE->root_labels[n],"语言解锁: 已加载",96);
   STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;continue;
  }
  if(equal(STATE->menu_ids[i],"font_ext.enable")){
   native_utf16(STATE->root_labels[n],"拓展字符集: 已加载",96);
   STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;continue;
  }
  if(nt>=0x7201&&nt<=0x7203){
   if(!seen_vspec){seen_vspec=1;native_utf16(STATE->root_labels[n],"视频规格扩展: 已加载",96);
    STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;}
   continue;
  }
  if(nt==0x2ef){
   if(!seen_shutter){seen_shutter=1;native_utf16(STATE->root_labels[n],"自定义快门音: 已加载",96);
    STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;}
   continue;
  }
  if(STATE->grid&&(i==STATE->grid->menu_index[0]||i==STATE->grid->menu_index[1])){
   if(!seen_grid){seen_grid=1;native_utf16(STATE->root_labels[n],"取景网格线: 已加载",96);
    STATE->root_map[n]=-1;STATE->root_arrow[n]=0;n++;}
   continue;
  }
  memcpy(STATE->root_labels[n],STATE->lists[i]->title,sizeof(STATE->root_labels[n]));
  STATE->root_map[n]=(int8_t)i;STATE->root_arrow[n]=1;n++;
 }
 STATE->root_count=n;
}
static z63_status_t native_menu_unregister(const z63_menu_item_t *item){
 if(!item||!item->id||!item->on_change)return Z63_ERR_INVALID;
 for(unsigned i=0;i<STATE->menu_count;i++){
  const z63_menu_item_t *current=&STATE->menu[i];
  if(!current->on_change||!equal(current->id,item->id))continue;
  if(current->on_change!=item->on_change||current->user_ctx!=item->user_ctx)
   return Z63_ERR_DENIED;
  const uint8_t *menu=native_current_menu();
  if(menu){
   unsigned id=*(const uint16_t *)(menu+2);
   if(id==NATIVE_ROOT_ID||id==NATIVE_LIST_FIRST+i)return Z63_ERR_BUSY;
  }
  memset(&STATE->menu[i],0,sizeof(STATE->menu[i]));
  if(STATE->native_lists_installed){
   native_root_rebuild();
   native_list_prepare(STATE->lists[NATIVE_MENU_CAPACITY],NATIVE_ROOT_ID,STATE->root_count,1);
  }
  return Z63_OK;
 }
 return Z63_ERR_INVALID;
}

static int native_lists_publish(void){
 if(!STATE->menu_count)return 1;
 native_root_rebuild();
 if(STATE->native_lists_installed){
  native_list_prepare(STATE->lists[NATIVE_MENU_CAPACITY],NATIVE_ROOT_ID,STATE->root_count,1);return 1;
 }
 uint32_t branch=0x14000000|((((uintptr_t)native_list_resolve-0x403edb18ULL)/4)&0x3ffffff);
 uint32_t resolve_word=*(const uint32_t *)0x403edb18ULL;
 uint32_t startup_word=*(const uint32_t *)0x40d66ef0ULL;
 if(resolve_word!=0x7100181fu && resolve_word!=branch){
  *(volatile uint32_t *)0xa165f0198ULL=0x101u;
  *(volatile uint32_t *)0xa165f019cULL=resolve_word;
  return 0;
 }
 if(startup_word!=TARGET_STARTUP_WORD){
  *(volatile uint32_t *)0xa165f0198ULL=0x102u;
  *(volatile uint32_t *)0xa165f019cULL=startup_word;
  return 0;
 }

 native_list_t *root=ALLOC(sizeof(*root),0);
 if(!root){
  *(volatile uint32_t *)0xa165f0198ULL=0x103u;
  *(volatile uint32_t *)0xa165f019cULL=0u;
  return 0;
 }
 memset(root,0,sizeof(*root));STATE->lists[NATIVE_MENU_CAPACITY]=root;
 native_utf16(root->title,"Z63RT 2.0 插件",96);
 native_list_prepare(root,NATIVE_ROOT_ID,STATE->root_count,1);
 if(resolve_word!=branch){
  *(uint32_t *)(0x403edb18ULL+DELTA)=branch;
  z63_c201_cache_sync_exec((void *)(0x403edb18ULL+DELTA),4);
 }

 STATE->native_lists_installed=1;return 1;
}

static int native_dynamic_callback_valid(uintptr_t pc){
 if(!pc||(pc&3u))return 0;
 if(pc>=STATE->initializing_text&&pc-STATE->initializing_text<STATE->initializing_size)return 1;
 for(unsigned i=0;i<STATE->executions;i++){
  uintptr_t base=STATE->callback_text[i].start;
  if(pc>=base&&pc-base<STATE->callback_text[i].size)return 1;
 }
 return 0;
}
static z63_status_t native_dynamic_register(const z63_native_list_registration_t *r){
 if(!r||r->struct_size!=sizeof(*r)||r->slot>=NATIVE_DYNAMIC_COUNT||!r->title||r->count>NATIVE_LIST_ROWS||(!r->labels&&r->count))return Z63_ERR_INVALID;
 if(!native_dynamic_callback_valid((uintptr_t)r->on_select))return Z63_ERR_DENIED;
 native_list_t *list=STATE->dynamic_lists[r->slot];
 if(!list){list=ALLOC(sizeof(*list),0);if(!list)return Z63_ERR_NOMEM;memset(list,0,sizeof(*list));STATE->dynamic_lists[r->slot]=list;}
 if(!native_utf16(list->title,r->title,112))return Z63_ERR_INVALID;
 for(unsigned i=0;i<r->count;i++)if(!native_utf16(list->labels[i],r->labels[i],112))return Z63_ERR_INVALID;
 native_list_prepare(list,NATIVE_DYNAMIC_FIRST+r->slot,r->count,0);
 STATE->dynamic_registration[r->slot]=*r;STATE->dynamic_registration[r->slot].labels=NULL;
 return Z63_OK;
}
static z63_status_t native_dynamic_is_open(uint32_t slot,uint32_t *open){
 if(slot>=NATIVE_DYNAMIC_COUNT||!open)return Z63_ERR_INVALID;
 const uint8_t *menu=native_current_menu();
 *open=menu&&*(const uint16_t *)(menu+2)==NATIVE_DYNAMIC_FIRST+slot;
 return Z63_OK;
}
static z63_status_t native_dynamic_open(uint32_t slot){
 if(slot>=NATIVE_DYNAMIC_COUNT||!STATE->dynamic_lists[slot]||!STATE->native_lists_installed)return Z63_ERR_INVALID;
 const uint8_t *current=native_current_menu();
 if(!current||*(const uint16_t *)current!=2){
  /* Standalone lists must not inherit My Menu's inactive tab widgets. */
  native_list_t *list=STATE->dynamic_lists[slot];
  *(void **)(list->menu+8)=NULL;
  for(unsigned row=0;row<list->count;row++)
   for(unsigned j=0;j<16;j++)if(list->actions[row][j].callback==(uintptr_t)native_list_activate)
    list->actions[row][j].target=0x713;
 }
 ((uint32_t (*)(uint32_t,uint32_t))0x403be714ULL)(2,NATIVE_DYNAMIC_FIRST+slot);return Z63_OK;
}
