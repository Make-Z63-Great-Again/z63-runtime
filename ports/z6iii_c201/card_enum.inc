/* Native enum/list dispatch. All content, row mappings and codec policy are
 * supplied synchronously by the resident module. Only stock bindings live here. */
struct native_enum_state {
 z63_native_enum_registration_t registration;
 native_list_t list;
 int16_t source[32];uint32_t values[32],widgets[32];
 uint16_t summaries[32][96];
 uintptr_t stock_populate,parent_callbacks[5],tone_populate,tone_callbacks[5];
 const void *stock_menu_callbacks,*stock_rows,*stock_events,*stock_parent_callbacks;
 const void *stock_movie_events,*stock_tone_events,*stock_tone_callbacks;
 uint16_t stock_count;
 uint32_t installed,origin,pending,pending_row;
 native_event_t parent_actions[10][16],tone_actions[9][16];
 const native_event_t *parent_events[10],*tone_events[9];
};
#define ENUM_ID(t) (0x7200u+(t))
static int enum_activation(uint64_t e){return e==0x2b3||e==0x2b8||e==0x2cc||e==0x2db;}
static native_enum_state_t *enum_for_menu(unsigned id){
 if(id==0x2f1)return STATE->enums[0];
 return id>ENUM_ID(0)&&id<ENUM_ID(4)?STATE->enums[id-ENUM_ID(0)]:NULL;
}
static void *native_enum_resolve(uint32_t kind,uint32_t id){
 native_enum_state_t *e=enum_for_menu((uint16_t)id);
 return kind==2&&id!=0x2f1&&e&&e->installed?e->list.menu:NULL;
}
static uint32_t enum_selected(native_enum_state_t *e){
 return e->registration.get_selected?e->registration.get_selected(e->registration.user_ctx):UINT32_MAX;
}
static void enum_populate(void *menu){
 unsigned id=*(uint16_t *)((uint8_t *)menu+2);native_enum_state_t *e=enum_for_menu(id);if(!e)return;
 unsigned resume_row=(id!=0x2f1&&e->pending)?e->pending_row:UINT32_MAX;
 if(id!=0x2f1)for(unsigned t=1;t<4;t++)if(STATE->enums[t])STATE->enums[t]->pending=0;
 if(e->stock_populate)((void (*)(void *))e->stock_populate)(menu);
 int has_followup=(id!=0x2f1)&&!!(e->registration.followup_row_mask&(1u<<e->origin));
 for(unsigned i=0;i<e->registration.count;i++){
  native_list_row(menu,i,e->list.labels[i],has_followup);
  if(id!=0x2f1)for(unsigned j=0;j<16;j++)
   if(e->list.actions[i][j].event==0x2b3||e->list.actions[i][j].event==0x2cc)
    e->list.actions[i][j].target=has_followup?0x712:0x713;
 }
 unsigned selected=resume_row<e->registration.count?resume_row:enum_selected(e);
 if(selected<e->registration.count){
  if(id==0x2f1){unsigned stock=((uint32_t (*)(uint32_t))0x403ffcd0ULL)(0x2001bba);
   if(stock<5)((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,0x3be2+stock,0);}
  ((void (*)(void *,uint32_t))0x403c0f8cULL)(menu,e->widgets[selected]);
  ((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,e->widgets[selected],1);
 }
 void *header=((void *(*)(uint32_t,void *))0x403ada94ULL)(0x1485,(uint8_t *)menu+0x18);
 native_text(header,e->list.title);
}
static void enum_shutter_summary(void *menu){
 ((void (*)(void *))0x405cff08ULL)(menu);native_enum_state_t *e=STATE->enums[0];
 unsigned selected=enum_selected(e);
 void *value=((void *(*)(void *,uint32_t,uint32_t))0x4052c900ULL)(menu,0x3be1,0x4dc0);
 if(selected>=e->registration.count){if(value)*(uint32_t *)((uint8_t *)value+0x18)=0;return;}
 void *label=((void *(*)(void *,uint32_t))0x403c0960ULL)(menu,2);
 if(!value||!label)return;
 ((void (*)(void *))0x40337570ULL)(value);((void (*)(void *))0x40337570ULL)(label);
 uint8_t *cache=*(uint8_t **)((uint8_t *)value+0x68);
 const uint8_t *face=*(const uint8_t **)((uint8_t *)label+0x68);if(!cache||!face)return;
 memcpy(cache+8,face+8,12);cache[0x21]=face[0x21];
 *(uint32_t *)(cache+0x40)=*(const uint32_t *)(face+0x40);*(uint32_t *)(cache+0x44)=4;
 *(uint32_t *)((uint8_t *)value+0x18)=2;*(uint32_t *)(cache+0x60)=2;
 const uint16_t *text=e->summaries[selected];unsigned n=0;while(text[n])n++;
 *(const uint16_t **)(cache+0x28)=text;*(const uint16_t **)(cache+0x80)=text;
 *(uint32_t *)(cache+0x30)=n*2;*(uint32_t *)(cache+0x34)=n*2;
}
static void enum_commit(native_enum_state_t *e,unsigned row){
 if(row<e->registration.count&&e->registration.on_select)
  e->registration.on_select(e->values[row],e->registration.user_ctx);
}
static void enum_activate(void *event){
 void *menu=*(void **)event;unsigned id=*(uint16_t *)((uint8_t *)menu+2);
 native_enum_state_t *e=enum_for_menu(id);int row=native_selected(id);
 if(!e||row<0||(unsigned)row>=e->registration.count)return;
 enum_commit(e,(unsigned)row);
 if(id==0x2f1){if(e->source[row]>=0&&enum_selected(e)>=e->registration.count)((void (*)(void *))0x405d0240ULL)(event);else if(e->source[row]<0&&enum_selected(e)==(unsigned)row)shutter_audio_preview();}
 else if(enum_selected(e)==(unsigned)row){void *origin=native_menu(0x116);
  uint8_t *parent=origin;
  unsigned cursor=*(uint16_t *)(parent+0x32)+*(uint16_t *)(parent+0x58);
  if(cursor==e->origin)((void (*)(void *))0x40590708ULL)(&origin);}
}
static void enum_right(void *event){
 void *menu=*(void **)event;unsigned id=*(uint16_t *)((uint8_t *)menu+2);
 native_enum_state_t *e=enum_for_menu(id);int row=native_selected(id);
 if(!e||row<0||(unsigned)row>=e->registration.count)return;
 if(e->registration.followup_row_mask&(1u<<e->origin)){
  for(unsigned t=1;t<4;t++)if(STATE->enums[t])STATE->enums[t]->pending=0;
  e->pending=1;e->pending_row=(unsigned)row;
  uint8_t *origin=native_menu(0x116),*desc=*(uint8_t **)(origin+0x50);
  const uint8_t *rows=*(const uint8_t *const *)(desc+0x10);
  uint32_t widget=*(const uint32_t *)(rows+e->origin*0x2c+0x18);
  ((void (*)(void *,uint32_t))0x403c0f8cULL)(origin,widget);
  ((uint32_t (*)(uint32_t,uint32_t))0x403be714ULL)(2,0x117);
 }else enum_activate(event);
}
static void enum_movie_activate(void *event){
 (void)event;int row=native_selected(0x116);if(row<0||row>=32)return;
 for(unsigned t=1;t<4;t++){native_enum_state_t *e=STATE->enums[t];
  if(e&&(e->registration.parent_row_mask&(1u<<row))){
   e->origin=(unsigned)row;e->pending=0;
   ((uint32_t (*)(uint32_t,uint32_t))0x403be714ULL)(2,ENUM_ID(t));return;}}
}
static void enum_tone_populate(void *menu){
 native_enum_state_t *active=NULL,*owner=NULL;uint32_t saved=0;
 for(unsigned t=1;t<4;t++)if(STATE->enums[t]){if(!owner&&STATE->enums[t]->tone_populate)owner=STATE->enums[t];if(STATE->enums[t]->pending)active=STATE->enums[t];}
 if(active){
  uint8_t *origin=native_menu(0x116),*desc=*(uint8_t **)(origin+0x50);
  const uint8_t *rows=*(const uint8_t *const *)(desc+0x10);
  uint32_t widget=*(const uint32_t *)(rows+active->origin*0x2c+0x18);
  saved=*(uint32_t *)(active->list.rows[active->pending_row]+0x18);
  *(uint32_t *)(active->list.rows[active->pending_row]+0x18)=widget;
 }
 if(owner)((void (*)(void *))owner->tone_populate)(menu);
 if(active)*(uint32_t *)(active->list.rows[active->pending_row]+0x18)=saved;
}
static void enum_tone_activate(void *event){
 native_enum_state_t *active=NULL;uint32_t saved=0;
 for(unsigned t=1;t<4;t++){native_enum_state_t *e=STATE->enums[t];if(e&&e->pending){
  enum_commit(e,e->pending_row);if(enum_selected(e)!=e->pending_row)return;
  active=e;break;}}
 if(active){
  uint8_t *origin=native_menu(0x116),*desc=*(uint8_t **)(origin+0x50);
  const uint8_t *rows=*(const uint8_t *const *)(desc+0x10);
  uint32_t widget=*(const uint32_t *)(rows+active->origin*0x2c+0x18);
  saved=*(uint32_t *)(active->list.rows[active->pending_row]+0x18);
  *(uint32_t *)(active->list.rows[active->pending_row]+0x18)=widget;
 }
 ((void (*)(void *))0x40590fc0ULL)(event);
 if(active){*(uint32_t *)(active->list.rows[active->pending_row]+0x18)=saved;active->pending=0;}
}
static z63_status_t native_enum_register(const z63_native_enum_registration_t *r){
 if(!r||r->struct_size!=sizeof(*r)||r->target>=4||!r->count||r->count>32||
    !r->labels||!r->title||!r->get_selected||!r->on_select)return Z63_ERR_INVALID;
 native_enum_state_t *e=STATE->enums[r->target];
 if(e&&e->installed)return Z63_ERR_BUSY;
 if(!e){e=ALLOC(sizeof(*e),0);if(!e)return Z63_ERR_NOMEM;memset(e,0,sizeof(*e));STATE->enums[r->target]=e;}
 if(!native_utf16(e->list.title,r->title,96))return Z63_ERR_INVALID;
 for(unsigned i=0;i<r->count;i++){
  if(!native_utf16(e->list.labels[i],r->labels[i],96)||
     !native_utf16(e->summaries[i],r->summary_labels?r->summary_labels[i]:r->labels[i],96))return Z63_ERR_INVALID;
  e->source[i]=r->source_rows?r->source_rows[i]:-1;e->values[i]=r->values?r->values[i]:i;
  if(e->source[i]<-1||e->source[i]>4)return Z63_ERR_INVALID;
 }
 e->registration=*r;e->registration.labels=NULL;e->registration.source_rows=NULL;
 e->registration.values=NULL;e->registration.summary_labels=NULL;e->registration.title=NULL;
 e->registration.menu_id=NULL;
 if(r->target)for(unsigned i=0;i<32;i++)if(r->parent_row_mask&(1u<<i)){e->origin=i;break;}
 if(r->menu_id)for(unsigned i=0;i<STATE->menu_count;i++)if(equal(STATE->menu_ids[i],r->menu_id))
  STATE->native_menu_target[i]=r->target?ENUM_ID(r->target):0x2ef;
 return Z63_OK;
}
static int enum_publish_shutter(native_enum_state_t *e){
 uint8_t *menu=native_menu(0x2f1),*desc=*(uint8_t **)(menu+0x50);
 const uint8_t *rows=*(const uint8_t *const *)(desc+0x10);
 const native_event_t *const *events=*(const native_event_t *const **)(desc+0x18);
 const uintptr_t *callbacks=*(const uintptr_t *const *)(menu+0x28);
 if((uintptr_t)rows!=0x43e37444||*(uint16_t *)(desc+0x20)!=5||callbacks[0]!=0x405d01bc)return 0;
 for(unsigned i=0;i<e->registration.count;i++){
  unsigned source=e->source[i]<0?0:(unsigned)e->source[i];
  memcpy(e->list.rows[i],rows+source*0x2c,0x2c);
  if(e->source[i]<0){*(uint32_t *)e->list.rows[i]=0;*(uint32_t *)(e->list.rows[i]+4)=0xffff;
   *(uint32_t *)(e->list.rows[i]+0x18)=0x3ef0+i;}
  e->widgets[i]=*(uint32_t *)(e->list.rows[i]+0x18);
  memcpy(e->list.actions[i],events[source],sizeof(e->list.actions[i]));
  for(unsigned j=0;j<16;j++)if(enum_activation(e->list.actions[i][j].event)){
   e->list.actions[i][j].callback=(uintptr_t)enum_activate;e->list.actions[i][j].predicate=0;e->list.actions[i][j].target=0x713;}
  e->list.events[i]=e->list.actions[i];
 }
 memcpy(e->list.callbacks,callbacks,sizeof(e->list.callbacks));e->stock_populate=callbacks[0];
 e->list.callbacks[0]=(uintptr_t)enum_populate;
 uint8_t *parent=native_menu(0x2ef);const uintptr_t *pc=*(const uintptr_t *const *)(parent+0x28);
 if(pc[4]!=0x405cff08)return 0;
 e->stock_menu_callbacks=callbacks;e->stock_rows=rows;e->stock_events=events;
 e->stock_count=*(uint16_t *)(desc+0x20);e->stock_parent_callbacks=pc;
 memcpy(e->parent_callbacks,pc,sizeof(e->parent_callbacks));e->parent_callbacks[4]=(uintptr_t)enum_shutter_summary;
 *(void **)(menu+0x28)=e->list.callbacks;*(void **)(desc+0x10)=e->list.rows;
 *(void **)(desc+0x18)=e->list.events;*(uint16_t *)(desc+0x20)=e->registration.count;
 *(void **)(parent+0x28)=e->parent_callbacks;e->installed=1;return 1;
}
static int native_enum_publish(void){
 int video_fresh=0;
 for(unsigned t=1;t<4;t++)if(STATE->enums[t]&&!STATE->enums[t]->installed)video_fresh=1;
 /* Validate both native surfaces before publishing any pointer or marking
  * callback ownership permanent. Preparation below has no fallible writes. */
 if(video_fresh){
  const uint8_t *movie=native_menu(0x116),*tone=native_menu(0x117);
  if(!movie||!tone)return 0;
  const uint8_t *md=*(const uint8_t *const *)(movie+0x50),*td=*(const uint8_t *const *)(tone+0x50);
  if(!md||!td||*(const uint16_t *)(md+0x20)!=10||*(const uint16_t *)(td+0x20)!=9)return 0;
 }
 native_enum_state_t *shutter=STATE->enums[0];
 if(shutter&&!shutter->installed&&!enum_publish_shutter(shutter))return 0;
 native_enum_state_t *owner=NULL;int fresh=0;
 for(unsigned t=1;t<4;t++)if(STATE->enums[t]){native_enum_state_t *e=STATE->enums[t];
  if(!owner)owner=e;if(e->installed)continue;fresh=1;
  native_list_prepare(&e->list,ENUM_ID(t),e->registration.count,0);
  for(unsigned i=0;i<e->registration.count;i++){
   e->widgets[i]=*(uint32_t *)(e->list.rows[i]+0x18);
   for(unsigned j=0;j<16;j++)if(enum_activation(e->list.actions[i][j].event)){
    int is_right=(e->list.actions[i][j].event==0x2b3||e->list.actions[i][j].event==0x2cc);
    e->list.actions[i][j].callback=(uintptr_t)(is_right?enum_right:enum_activate);
    e->list.actions[i][j].target=is_right?0x712:0x713;
   }
  }e->list.callbacks[0]=(uintptr_t)enum_populate;e->installed=1;
 }
 if(!owner||!fresh)return 1;
 uint8_t *menu=native_menu(0x116),*desc=*(uint8_t **)(menu+0x50);
 const native_event_t *const *events=*(const native_event_t *const **)(desc+0x18);
 owner->stock_movie_events=events;
 uint32_t mask=0;for(unsigned t=1;t<4;t++)if(STATE->enums[t])mask|=STATE->enums[t]->registration.parent_row_mask;
 for(unsigned i=0;i<10;i++){
  memcpy(owner->parent_actions[i],events[i],sizeof(owner->parent_actions[i]));owner->parent_events[i]=owner->parent_actions[i];
  if(mask&(1u<<i))for(unsigned j=0;j<16;j++)if(enum_activation(owner->parent_actions[i][j].event)){
   owner->parent_actions[i][j].callback=(uintptr_t)enum_movie_activate;owner->parent_actions[i][j].predicate=0;owner->parent_actions[i][j].target=0x712;}
 }*(void **)(desc+0x18)=owner->parent_events;
 menu=native_menu(0x117);desc=*(uint8_t **)(menu+0x50);events=*(const native_event_t *const **)(desc+0x18);
 owner->stock_tone_events=events;
 for(unsigned i=0;i<9;i++){
  memcpy(owner->tone_actions[i],events[i],sizeof(owner->tone_actions[i]));owner->tone_events[i]=owner->tone_actions[i];
  for(unsigned j=0;j<16;j++)if(owner->tone_actions[i][j].callback==0x40590fc0)owner->tone_actions[i][j].callback=(uintptr_t)enum_tone_activate;
 }*(void **)(desc+0x18)=owner->tone_events;
 const uintptr_t *tc=*(const uintptr_t *const *)(menu+0x28);
 owner->stock_tone_callbacks=tc;
 memcpy(owner->tone_callbacks,tc,sizeof(owner->tone_callbacks));
 owner->tone_populate=tc[0];owner->tone_callbacks[0]=(uintptr_t)enum_tone_populate;
 *(void **)(menu+0x28)=owner->tone_callbacks;return 1;
}

static void native_enum_unhook(void){
 if(STATE->magic!=0x53565250)return;
 native_enum_state_t *shutter=STATE->enums[0];
 if(shutter&&ram_ptr_ok(shutter)&&shutter->installed){
  uint8_t *menu=native_menu(0x2f1);
  uint8_t *desc=menu?*(uint8_t **)(menu+0x50):NULL;
  uint8_t *parent=native_menu(0x2ef);
  if(menu&&desc&&stock_ptr_ok(shutter->stock_menu_callbacks)&&
     stock_ptr_ok(shutter->stock_rows)&&stock_ptr_ok(shutter->stock_events)&&
     shutter->stock_count){
   *(const void **)(menu+0x28)=shutter->stock_menu_callbacks;
   *(const void **)(desc+0x10)=shutter->stock_rows;
   *(const void **)(desc+0x18)=shutter->stock_events;
   *(uint16_t *)(desc+0x20)=shutter->stock_count;
  }
  if(parent&&stock_ptr_ok(shutter->stock_parent_callbacks))
   *(const void **)(parent+0x28)=shutter->stock_parent_callbacks;
  shutter->installed=0;
  STATE->enums[0]=NULL;
 }
 for(unsigned t=1;t<4;t++){
  native_enum_state_t *e=STATE->enums[t];
  if(!e||!ram_ptr_ok(e))continue;
  if(e->installed){
   if(stock_ptr_ok(e->stock_movie_events)){
    uint8_t *menu=native_menu(0x116);
    uint8_t *desc=menu?*(uint8_t **)(menu+0x50):NULL;
    if(desc)*(const void **)(desc+0x18)=e->stock_movie_events;
   }
   if(stock_ptr_ok(e->stock_tone_events)||stock_ptr_ok(e->stock_tone_callbacks)){
    uint8_t *menu=native_menu(0x117);
    uint8_t *desc=menu?*(uint8_t **)(menu+0x50):NULL;
    if(desc&&stock_ptr_ok(e->stock_tone_events))*(const void **)(desc+0x18)=e->stock_tone_events;
    if(menu&&stock_ptr_ok(e->stock_tone_callbacks))*(const void **)(menu+0x28)=e->stock_tone_callbacks;
   }
   e->installed=0;
  }
  STATE->enums[t]=NULL;
 }
}

static void native_enum_abort(void){
 for(unsigned t=0;t<5;t++)if(STATE->enums[t]&&!STATE->enums[t]->installed){
  FREE(STATE->enums[t]);STATE->enums[t]=NULL;
 }
}
