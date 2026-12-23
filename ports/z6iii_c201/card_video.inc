static int video_ui_category(void)
{
 return VIDEO_UI_CATEGORY >= 0xb3u && VIDEO_UI_CATEGORY <= 0xb8u;
}

static uint32_t video_ui_active_icon(void)
{
 if(!STATE->published) return 0;
 uint32_t selected=STATE->registration.get_selected_value();
 for(unsigned i=0;i<STATE->registration.option_count;i++)
  if(STATE->options[i].value==selected && STATE->options[i].codec==frame_codec())
   return VIDEO_ICON_FIRST+STATE->options[i].icon_index;
 return 0;
}

static const video_icon_resource_t *video_ui_resource(uint32_t id)
{
 if (id - VIDEO_ICON_FIRST < STATE->registration.icon_count) return &STATE->picker_icons[id - VIDEO_ICON_FIRST];
 if (id - VIDEO_STANDBY_FIRST < STATE->registration.icon_count) return &STATE->standby_icons[id - VIDEO_STANDBY_FIRST];
 return NULL;
}

uint32_t video_ui_grid_icon(void *widget, uint32_t kind, uint32_t stock)
{
 if (kind == 1 && stock_icon(stock)) {
  uint32_t icon = video_ui_active_icon();
  if (icon) stock = icon;
 }
 return ((uint32_t (*)(void *, uint32_t, uint32_t))0x40409f44ULL)(widget, kind, stock);
}

static unsigned video_ui_preset_index(unsigned slot)
{
 if (!video_ui_category() || VIDEO_UI->codec != frame_codec() ||
     slot < VIDEO_UI->stock_count || slot >= VIDEO_UI_COUNT) return FRAME->count;
 unsigned index = slot - VIDEO_UI->stock_count;
 return index < VIDEO_UI->added_count ? index : FRAME->count;
}

static void video_ui_add_presets(void)
{
 if (!video_ui_category()) return;
 unsigned total = VIDEO_UI_COUNT;
 if (VIDEO_UI->added_count && total == VIDEO_UI->stock_count + VIDEO_UI->added_count &&
     VIDEO_UI_ROWS[VIDEO_UI->stock_count][0] == VIDEO_ICON_FIRST)
 {
  total = VIDEO_UI->stock_count;
#if Z63_OG_HEVC_PROBE
  /* The next codec may have no custom entries. Drop our previous tail. */
  VIDEO_UI_COUNT = (uint16_t)total;
  *(volatile uint16_t *)0xa03488630ULL = VIDEO_UI_COUNT;
  if (VIDEO_UI_CURSOR >= total) VIDEO_UI_CURSOR = 0;
  if (VIDEO_UI_HIGHLIGHT >= total) VIDEO_UI_HIGHLIGHT = 0;
  if (VIDEO_UI_COMMITTED >= total) VIDEO_UI_COMMITTED = 0;
#endif
 }
 VIDEO_UI->stock_count = total;
 VIDEO_UI->added_count = 0;
 frame_configure();
 VIDEO_UI->codec = FRAME->codec;
 if (total > VIDEO_UI_CAPACITY || FRAME->count > VIDEO_UI_CAPACITY - total ||
     !FRAME->count || !total) return;
 uint32_t active = video_ui_active_icon();
 unsigned selected = total;
 for (unsigned i = 0; i < FRAME->count; ++i) {
  VIDEO_UI_ROWS[total+i][0] = VIDEO_ICON_FIRST + i;
  VIDEO_UI_ROWS[total+i][1] = VIDEO_ICON_FIRST + i;
  if (*(const uint32_t *)(FRAME->rows[FRAME->stock_count+i] + 0x14) ==
      FRAME_ICON_FIRST + active - VIDEO_ICON_FIRST && active) selected = total + i;
 }
 VIDEO_UI->added_count = FRAME->count;
 VIDEO_UI_COUNT = (uint16_t)(total + FRAME->count);
 *(volatile uint16_t *)0xa03488630ULL = VIDEO_UI_COUNT;
 if (selected >= total && selected < VIDEO_UI_COUNT) {
  VIDEO_UI_CURSOR = (uint16_t)selected;
  VIDEO_UI_HIGHLIGHT = (uint16_t)selected;
  VIDEO_UI_COMMITTED = (uint16_t)selected;
 }
}

void video_ui_stock_list(void)
{
 ((void (*)(void))0x404ff730ULL)();
 video_ui_add_presets();
}

void video_ui_raw_list(void)
{
 ((void (*)(void))0x404ff828ULL)();
 video_ui_add_presets();
}

static unsigned video_ui_physical_slot(unsigned slot)
{
 unsigned width = VIDEO_UI_PAGE_WIDTH;
 if (video_ui_category() && VIDEO_UI->added_count &&
     slot >= VIDEO_UI->stock_count && slot < VIDEO_UI_COUNT &&
     width && width <= VIDEO_UI->stock_count) return slot % width;
 return slot;
}

unsigned video_ui_picker_close_slot(void)
{
 unsigned slot = ((unsigned (*)(void))0x404fb530ULL)();
 return video_ui_physical_slot(slot);
}

const video_ui_widget_t *video_ui_picker_widget(unsigned group, unsigned slot)
{
 /* Nikon allocates one widget per stock slot. Reuse first-page widgets
  * at the same horizontal offset when a later page has no OEM widget. */
 unsigned width = VIDEO_UI_PAGE_WIDTH;
 if (!group && width && slot / width == VIDEO_UI_HIGHLIGHT / width) {
  slot = video_ui_physical_slot(slot);
 }
 const video_ui_widget_t *stock =
   ((const video_ui_widget_t *(*)(unsigned, unsigned))0x404ed8e0ULL)(group, slot);
 if (!stock || !video_ui_category() || !VIDEO_UI->added_count || stock->kind >= 2 ||
     !stock->count || stock->count + VIDEO_UI->added_count > VIDEO_UI_WIDGET_CAPACITY) return stock;
 if (!stock_icon(stock->rows[0].resource)) return stock;
 if (!VIDEO_UI->rows) VIDEO_UI->rows = ALLOC(VIDEO_UI_WIDGET_CAPACITY * sizeof(*VIDEO_UI->rows), 0);
 if (!VIDEO_UI->rows) return stock;
 VIDEO_UI->widget = *stock;
 memcpy(VIDEO_UI->rows, stock->rows, stock->count * sizeof(*stock->rows));
 for (unsigned i = 0; i < VIDEO_UI->added_count; ++i) {
  uint32_t icon = *(const uint32_t *)(FRAME->rows[FRAME->stock_count+i] + 0x14);
  VIDEO_UI->rows[stock->count+i] =
   (video_ui_row_t){VIDEO_ICON_FIRST + i, 1u, VIDEO_ICON_FIRST + icon - FRAME_ICON_FIRST, 0, 0};
 }
 VIDEO_UI->widget.rows = VIDEO_UI->rows;
 VIDEO_UI->widget.count += VIDEO_UI->added_count;
 return &VIDEO_UI->widget;
}

extern void video_picker_title_native(const video_ui_widget_t *stock, unsigned force);

void video_ui_picker_title(const video_ui_widget_t *stock, unsigned force)
{
 if (stock && stock->identifier == VIDEO_PICKER_TITLE && video_ui_category() &&
     VIDEO_UI->added_count && stock->count + VIDEO_UI->added_count <= VIDEO_UI_WIDGET_CAPACITY) {
  if (!VIDEO_UI->title_rows) VIDEO_UI->title_rows = ALLOC(VIDEO_UI_WIDGET_CAPACITY * sizeof(*VIDEO_UI->title_rows), 0);
  if (!VIDEO_UI->title_rows) { video_picker_title_native(stock, force); return; }
  VIDEO_UI->title = *stock;
  memcpy(VIDEO_UI->title_rows, stock->rows, stock->count * sizeof(*stock->rows));
  for (unsigned i = 0; i < VIDEO_UI->added_count; ++i) {
   VIDEO_UI->title_rows[stock->count+i] =
    (video_ui_row_t){VIDEO_ICON_FIRST + i, 2u, VIDEO_TITLE_FIRST + i, 0, 0};
  }
  VIDEO_UI->title.rows = VIDEO_UI->title_rows;
  VIDEO_UI->title.count += VIDEO_UI->added_count;
  stock = &VIDEO_UI->title;
 }
 video_picker_title_native(stock, force);
}

/* Supply the alternate UTF-16 text through Nikon's localized text loader.
 * The caller still resolves layout and font settings from the stock title. */
void video_ui_title_resource(unsigned language, uint32_t id,
                             const uint16_t **text, uint32_t *bytes)
{
 unsigned index = id - VIDEO_TITLE_FIRST;
 if (index < FRAME_EXT_ROWS) {
  *text = FRAME->picker_labels[index];
  unsigned units = 0;
  while ((*text)[units]) ++units;
  *bytes = units * sizeof(**text);
 } else {
  ((void (*)(unsigned, uint32_t, const uint16_t **, uint32_t *))0x40339f30ULL)(
   language, id, text, bytes);
 }
}

void video_ui_picker_commit(uintptr_t first, uintptr_t second, uintptr_t third)
{
 if (video_ui_category() && native_selected(VIDEO_FRAME_PICKER) >= 0) {
  unsigned index = video_ui_preset_index(VIDEO_UI_CURSOR);
  if (VIDEO_UI_CURSOR >= VIDEO_UI->stock_count && VIDEO_UI->added_count) {
   if (index < FRAME->count) frame_apply(FRAME->presets[index]);
   return;
  }
  if (video_ui_active_icon() &&
      !frame_apply(STATE->registration.stock_value)) return;
 }
 ((void (*)(uintptr_t, uintptr_t, uintptr_t))0x404fabccULL)(first, second, third);
}

#define VIDEO_OSD_ROOT 0xa0343cc20ULL

uint32_t video_ui_standby_icon(const uint8_t *widget, uint32_t kind, uint32_t stock)
{
 /* Diagnostic control: leave menu selection intact and pass the original
  * resource ID to the OEM renderer in both live view and recording. */
#if !defined(Z63_OG_STOCK_OSD) || !Z63_OG_STOCK_OSD
 uint32_t id = *(const uint32_t *)widget;
 if (kind == 1 && (id == 0x1e10u || id == 0x1e11u) &&
     *(const uintptr_t *)(widget + 0x40) == VIDEO_OSD_ROOT &&
     *(const uint64_t *)(widget + 0x10) == 0x7e0298005a0254ULL) {
  uint32_t icon = video_ui_active_icon();
  if (icon) {
   stock = id == 0x1e10u ? VIDEO_STANDBY_FIRST + icon - VIDEO_ICON_FIRST : icon;
  }
 }
#endif
 return ((uint32_t (*)(const uint8_t *, uint32_t, uint32_t))0x40409f44ULL)(widget, kind, stock);
}

/* Both picker and OSD also use the direct PNG dispatch path. */
void video_ui_direct_resource(uint32_t id, uint32_t *size, const uint8_t **data)
{
 const video_icon_resource_t *icon = video_ui_resource(id);
 if (icon) { *size=icon->size; *data=icon->png; return; }
 ((void (*)(uint32_t,uint32_t *,const uint8_t **))0x40339b30ULL)(id,size,data);
}

void video_ui_mapped_resource(uint32_t id,uint32_t *size,const uint8_t **data)
{
 if (video_ui_resource(id)) {video_ui_direct_resource(id,size,data);return;}
 ((void (*)(uint32_t,uint32_t *,const uint8_t **))0x40339ac8ULL)(id,size,data);
}



static void frame_populate(void *menu)
{
 FRAME->stock_populate(menu);
 FRAME->drawn = 0;
 for (unsigned i = 0; i < FRAME->count; ++i) {
  unsigned index = FRAME->stock_count + i;
  uint8_t *row = ((void *(*)(void *, uint32_t))0x403c0960ULL)(menu, index);
  if (!row) continue;
  ((void (*)(void *,uint32_t,uint32_t))0x403c2f78ULL)(menu,index,0);
  ((uint32_t (*)(void *,uint32_t,uint32_t))0x40331d04ULL)(row,2,0x2e4);
  ((void (*)(void *))0x40337570ULL)(row);
  uint8_t *cache = *(uint8_t **)(row+0x68);
  if (!cache) continue;
  row[0x3c] = 0;
  const char *label = FRAME->labels[i];
  uint32_t length = 0;
  while (label[length]) ++length;
  /* Format 2 takes single-byte input. The native HIF initializer allocates
   * its own glyph buffer and the cache destructor releases it. */
  ((void (*)(void *))0x402f6ca0ULL)(cache+8);
  *(const char **)(cache+0x28) = label;
  *(uint32_t *)(cache+0x30) = length;
  *(uint32_t *)(cache+0x34) = length;
  *(uint32_t *)(cache+0x44) = 2;
  ((void (*)(void *))0x402f6940ULL)(cache+8);
  ++FRAME->drawn;
 }
 for(unsigned i=0;i<FRAME->count;i++)if(FRAME->presets[i]==STATE->registration.get_selected_value()) {
  ((void (*)(void *,uint32_t))0x403c0f8cULL)(menu,FRAME_EXT_WIDGET_FIRST+i);
  ((void (*)(void *,uint32_t,uint32_t))0x403c0ffcULL)(menu,FRAME_EXT_WIDGET_FIRST+i,1);
 }
}

static void frame_configure(void)
{
 if (!FRAME->stock_populate) return;
 uint8_t *menu = native_menu(0x118);
 uint8_t *desc = *(uint8_t **)(menu + 0x50);
 uint32_t file_type = ((uint32_t (*)(uint32_t))0x403ffcd0ULL)(0x6000f06);
 const uint8_t *stock_rows = (const uint8_t *)0x43cb628cULL;
 const uint32_t *stock_meta = (const uint32_t *)0x42bd02dcULL;
 unsigned kept = 0;
 for (unsigned s = 0; s < FRAME_STOCK_ROWS; ++s) {
  if (stock_meta[s * 6 + 1] != file_type) continue;
  memcpy(FRAME->rows[kept], stock_rows + s * FRAME_ROW_SIZE, FRAME_ROW_SIZE);
  FRAME->events[kept] = FRAME->stock_events;
  ++kept;
 }
 if (!kept) {
  memcpy(FRAME->rows, stock_rows, FRAME_STOCK_ROWS * FRAME_ROW_SIZE);
  for (unsigned s = 0; s < FRAME_STOCK_ROWS; ++s) FRAME->events[s] = FRAME->stock_events;
  kept = FRAME_STOCK_ROWS;
 }
 FRAME->stock_count = kept;
 FRAME->codec = frame_codec(); FRAME->count = 0;
 for (unsigned j=0;j<STATE->registration.option_count;j++) {
  const z63_video_ui_option_t *o=&STATE->options[j];
  if(o->codec!=FRAME->codec) continue;
  unsigned i=FRAME->count++;
  uint8_t *row = FRAME->rows[kept + i];
  memcpy(row, stock_rows, FRAME_ROW_SIZE);
  *(uint32_t *)row = 0;
  *(uint32_t *)(row + 4) = 0xffff;
  *(uint32_t *)(row + 0x18) = FRAME_EXT_WIDGET_FIRST + i;
  *(uint32_t *)(row + 0x14) = FRAME_ICON_FIRST + o->icon_index;
  FRAME->events[kept + i] = FRAME->extension_events;
  FRAME->presets[i]=o->value;
  memcpy(FRAME->labels[i],o->label,32);
  for(unsigned k=0;k<32;k++) FRAME->picker_labels[i][k]=(uint8_t)o->label[k];
 }
 *(uint16_t *)(desc+0x20)=kept+FRAME->count;
}
static int frame_apply(uint32_t value)
{
 z63_menu_item_t *item=&STATE->menu[STATE->video_menu];
 if(!STATE->published || !item->on_change) return 0;
 item->on_change(value,item->user_ctx);
 return STATE->registration.get_selected_value()==value ||
        (value==STATE->registration.stock_value && !video_ui_active_icon());
}

static void frame_stock_activate(void *event)
{
 if (video_ui_active_icon() &&
     !frame_apply(STATE->registration.stock_value)) return;
 ((void (*)(void *))0x4059377cULL)(event);
}

static void frame_extension_activate(void *event)
{
 (void)event;
 int index = native_selected(0x118) - (int)FRAME->stock_count;
 if (index >= 0 && (unsigned)index < FRAME->count && frame_codec() == FRAME->codec)
  frame_apply(FRAME->presets[index]);
}

__attribute__((noinline)) void frame_enter(void *event)
{
 frame_configure();
 ((void (*)(void *))0x403c2c5cULL)(event);
}

static void native_install_frame_size(void)
{
 uint8_t *menu = native_menu(0x118);
 uint8_t *desc = *(uint8_t **)(menu + 0x50);
 const void *rows = *(const void **)(desc + 0x10);
 const native_event_t *const *events = *(const native_event_t *const **)(desc + 0x18);
 const uintptr_t *callbacks = *(const uintptr_t **)(menu + 0x28);
 if ((uintptr_t)rows != 0x43cb628c || (uintptr_t)events != 0x43cb7860 ||
     *(uint16_t *)(desc + 0x20) != FRAME_STOCK_ROWS)
  return;

 memcpy(FRAME->rows, rows, FRAME_STOCK_ROWS * FRAME_ROW_SIZE);
 memcpy(FRAME->stock_events, events[0], sizeof(FRAME->stock_events));
 memcpy(FRAME->extension_events, events[0], sizeof(FRAME->extension_events));
 for (unsigned i = 0; i < 16; ++i) {
  if (FRAME->stock_events[i].callback == 0x4059377c) {
   FRAME->stock_events[i].callback = (uintptr_t)frame_stock_activate;
   FRAME->extension_events[i].callback = (uintptr_t)frame_extension_activate;
  }
 }
 for (unsigned i = 0; i < FRAME_STOCK_ROWS; ++i)
  FRAME->events[i] = FRAME->stock_events;
 for (unsigned i = 0; i < FRAME_EXT_ROWS; ++i) {
  uint8_t *row = FRAME->rows[FRAME_STOCK_ROWS + i];
  memcpy(row, rows, FRAME_ROW_SIZE);
  *(uint32_t *)row = 0;
  *(uint32_t *)(row + 4) = 0xffff;
  *(uint32_t *)(row + 0x18) = FRAME_EXT_WIDGET_FIRST + i;
  FRAME->events[FRAME_STOCK_ROWS + i] = FRAME->extension_events;
 }

 memcpy(FRAME->callbacks, callbacks, sizeof(FRAME->callbacks));
 FRAME->stock_callbacks = callbacks;
 FRAME->stock_populate = (void (*)(void *))callbacks[0];
 FRAME->callbacks[0] = (uintptr_t)frame_populate;
 *(void **)(menu + 0x28) = FRAME->callbacks;
 *(void **)(desc + 0x10) = FRAME->rows;
 *(void **)(desc + 0x18) = FRAME->events;
}

static void native_uninstall_frame_size(void)
{
 if (STATE->magic != 0x53565250 || !stock_ptr_ok(FRAME->stock_callbacks))
  return;
 uint8_t *menu = native_menu(0x118);
 uint8_t *desc = menu ? *(uint8_t **)(menu + 0x50) : NULL;
 if (menu && desc) {
  *(const void **)(menu + 0x28) = FRAME->stock_callbacks;
  *(const void **)(desc + 0x10) = (const void *)0x43cb628cULL;
  *(const void **)(desc + 0x18) = (const void *)0x43cb7860ULL;
  *(uint16_t *)(desc + 0x20) = FRAME_STOCK_ROWS;
 }
 FRAME->stock_callbacks = NULL;
}

