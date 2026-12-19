/* RAM-only adapter for the two stock photo release controls. */
enum {
 RELEASE_MENU = 0x8d,
 RELEASE_ROWS = 9,
 RELEASE_WIDGET = 0x3e4e,
 RELEASE_ROW_BYTES = 0x2c,
 RELEASE_EVENTS = 15,
 RELEASE_CONFIRM_EVENT = 5
};

struct release_ui_state {
 const z63_release_option_t *owner;
 z63_release_option_t option;
 uint32_t selected;
 uint16_t label[112];
 uint8_t *menu, *descriptor;
 const uint8_t *stock_rows;
 const native_event_t *const *stock_events;
 const uintptr_t *stock_callbacks;
 uint8_t rows[RELEASE_ROWS + 1][RELEASE_ROW_BYTES];
 const native_event_t *events[RELEASE_ROWS + 1];
 native_event_t actions[RELEASE_ROWS + 1][RELEASE_EVENTS];
 uintptr_t callbacks[5];
 uintptr_t quick_callbacks[5];
 _Alignas(8) uint8_t quick_config[0x28];
 uint16_t quick_icons[RELEASE_ROWS + 1];
 uint64_t quick_children[3 * (RELEASE_ROWS + 1)];
};

static void release_notify(uint32_t selected)
{
 release_ui_state_t *ui = STATE->release_ui;
 if (ui->selected == selected) return;
 ui->selected = selected;
 ui->option.on_select(ui->option.ctx, selected);
}

static void release_commit_single(void)
{
 const uint32_t properties[] = {0x0600020a, 0x06000209};
 const uint32_t values[] = {0, 0};
 ((void (*)(const uint32_t *, const uint32_t *, uint32_t))RELEASE_COMMIT)(
  properties, values, 2);
}

static void release_menu_select(void *event)
{
 release_ui_state_t *ui = STATE->release_ui;
 int row = native_selected(RELEASE_MENU);
 if (row < 0 || row > RELEASE_ROWS) return;
 unsigned stock = row ? (unsigned)row - 1 : 0;
 release_notify(row == 0);
 ((void (*)(void *))ui->stock_events[stock][RELEASE_CONFIRM_EVENT].callback)(event);
}

static void release_menu_populate(void *menu)
{
 release_ui_state_t *ui = STATE->release_ui;
 void *widget = ((void *(*)(void *, uint32_t))RELEASE_MENU_WIDGET)(menu, 0);
 native_text(widget, ui->label);
 if (ui->selected) {
  ((void (*)(void *, uint32_t))RELEASE_MENU_FOCUS)(menu, RELEASE_WIDGET);
  ((void (*)(void *, uint32_t, uint32_t))RELEASE_MENU_CURSOR)(menu, RELEASE_WIDGET, 1);
 } else {
  ((void (*)(void *))ui->stock_callbacks[0])(menu);
 }
}

static void release_quick_restore(void)
{
 if (*(const void **)(RELEASE_QUICK_OBJECT + 0x18) == STATE->release_ui->quick_callbacks) {
  *(const void **)(RELEASE_QUICK_OBJECT + 0x18) = RELEASE_QUICK_CALLBACKS;
  *(void **)(RELEASE_QUICK_OBJECT + 0x20) = RELEASE_QUICK_CONFIG;
 }
}

static unsigned release_quick_stock_row(unsigned row)
{
 return row ? row - 1 : 0;
}

static void release_quick_label(void)
{
 for (unsigned i = 0; i < 2; ++i) {
  void *parent = ((void *const *)RELEASE_QUICK_PARENTS)[i];
  void *widget = ((void *(*)(uint32_t, void *))0x403ada94ULL)(RELEASE_QUICK_WIDGET, parent);
  native_text(widget, STATE->release_ui->label);
 }
}

static void release_quick_select(unsigned row)
{
 if (row > RELEASE_ROWS) return;
 ((void (*)(unsigned))RELEASE_QUICK_SELECT)(release_quick_stock_row(row));
 release_notify(row == 0);
 if (!row) release_quick_label();
}

static void release_quick_child(unsigned row, unsigned child)
{
 if (row && row <= RELEASE_ROWS)
  ((void (*)(unsigned, unsigned))RELEASE_QUICK_CHILD)(row - 1, child);
}

static unsigned release_quick_disabled(unsigned row)
{
 if (row > RELEASE_ROWS) return 1;
 return ((unsigned (*)(unsigned))RELEASE_QUICK_DISABLED)(release_quick_stock_row(row));
}

extern void release_quick_init_native(void);

void release_quick_init(void)
{
 release_ui_state_t *ui = STATE->release_ui;
 release_quick_restore();
 release_quick_init_native();
 if (*(const void **)(RELEASE_QUICK_OBJECT + 0x18) != RELEASE_QUICK_CALLBACKS ||
     *(void **)(RELEASE_QUICK_OBJECT + 0x20) != RELEASE_QUICK_CONFIG ||
     RELEASE_QUICK_CALLBACKS[0] != RELEASE_QUICK_SELECT ||
     RELEASE_QUICK_CALLBACKS[1] != RELEASE_QUICK_CHILD ||
     RELEASE_QUICK_CALLBACKS[3] != RELEASE_QUICK_DISABLED ||
     *(uint32_t *)RELEASE_QUICK_CONFIG != RELEASE_ROWS ||
     *(uint32_t *)(RELEASE_QUICK_CONFIG + 4) != 1) return;
 memcpy(ui->quick_config, RELEASE_QUICK_CONFIG, sizeof(ui->quick_config));
 const uint16_t *icons = *(const uint16_t **)(ui->quick_config + 0x18);
 const uint64_t *children = *(const uint64_t **)(ui->quick_config + 0x20);
 if (!icons || !children) return;
 ui->quick_icons[0] = icons[0];
 memcpy(ui->quick_icons + 1, icons, RELEASE_ROWS * sizeof(*icons));
 memset(ui->quick_children, 0, 3 * sizeof(*children));
 memcpy(ui->quick_children + 3, children, RELEASE_ROWS * 3 * sizeof(*children));
 *(uint32_t *)ui->quick_config = RELEASE_ROWS + 1;
 uint32_t *cursor = (uint32_t *)(ui->quick_config + 8);
 *cursor = ui->selected && !*cursor ? 0 : *cursor + 1;
 *(void **)(ui->quick_config + 0x18) = ui->quick_icons;
 *(void **)(ui->quick_config + 0x20) = ui->quick_children;
 memcpy(ui->quick_callbacks, RELEASE_QUICK_CALLBACKS, sizeof(ui->quick_callbacks));
 ui->quick_callbacks[0] = (uintptr_t)release_quick_select;
 ui->quick_callbacks[1] = (uintptr_t)release_quick_child;
 ui->quick_callbacks[3] = (uintptr_t)release_quick_disabled;
 *(void **)(RELEASE_QUICK_OBJECT + 0x18) = ui->quick_callbacks;
 *(void **)(RELEASE_QUICK_OBJECT + 0x20) = ui->quick_config;
}

static void release_quick_draw(void)
{
 ((void (*)(void))RELEASE_QUICK_DRAW)();
 release_ui_state_t *ui = STATE->release_ui;
 if (RELEASE_QUICK == RELEASE_QUICK_OBJECT &&
     *(void **)(RELEASE_QUICK_OBJECT + 0x20) == ui->quick_config &&
     !*(const uint32_t *)(ui->quick_config + 8))
  release_quick_label();
}

static uint32_t release_branch(uintptr_t address, uintptr_t target, uint32_t opcode)
{
 intptr_t delta = (intptr_t)target - (intptr_t)address;
 if ((delta & 3) || delta < -0x8000000 || delta >= 0x8000000) return 0;
 return opcode | ((uint32_t)(delta / 4) & 0x3ffffff);
}

static void release_patch(uintptr_t address, uint32_t instruction)
{
 uint32_t *alias = (void *)(address + DELTA);
 *alias = instruction;
 RELEASE_CACHE_SYNC(alias, sizeof(*alias));
}

static z63_status_t release_attach(const z63_release_option_t *option)
{
 if (!option || !option->label ||
     !native_dynamic_callback_valid((uintptr_t)option->on_select))
  return Z63_ERR_INVALID;
 release_ui_state_t *ui = STATE->release_ui;
 if ((ui && ui->owner) || native_selected(RELEASE_MENU) >= 0 ||
     RELEASE_QUICK == RELEASE_QUICK_OBJECT) return Z63_ERR_BUSY;
 uint32_t init_branch = release_branch(RELEASE_QUICK_INIT, (uintptr_t)release_quick_init, 0x14000000);
 uint32_t draw_branch = release_branch(RELEASE_QUICK_DRAW_CALL, (uintptr_t)release_quick_draw, 0x94000000);
 if (!init_branch || !draw_branch ||
     *(const uint32_t *)RELEASE_QUICK_INIT != RELEASE_INIT_INSTRUCTION ||
     *(const uint32_t *)RELEASE_QUICK_DRAW_CALL != RELEASE_DRAW_INSTRUCTION)
  return Z63_ERR_UNSUPPORTED;

 uint8_t *menu = native_menu(RELEASE_MENU);
 uint8_t *desc = *(uint8_t **)(menu + 0x50);
 if (*(uint16_t *)(menu + 2) != RELEASE_MENU ||
     desc != (void *)RELEASE_DESCRIPTOR ||
     *(uint16_t *)(desc + 0x20) != RELEASE_ROWS ||
     *(const void **)(desc + 0x10) != (void *)RELEASE_STOCK_ROWS ||
     *(const void **)(desc + 0x18) != (void *)RELEASE_STOCK_EVENTS ||
     **(const uintptr_t **)(menu + 0x28) != RELEASE_STOCK_POPULATE)
  return Z63_ERR_UNSUPPORTED;
 uint16_t label[112];
 if (!*option->label || !native_utf16(label, option->label, sizeof(label) / sizeof(*label)))
  return Z63_ERR_INVALID;
 if (!ui) {
  ui = ALLOC(sizeof(*ui), 0);
  if (!ui) return Z63_ERR_NOMEM;
 }
 memset(ui, 0, sizeof(*ui));
 for (unsigned i = 0; label[i]; ++i) ui->label[i] = label[i];
 ui->owner = option;
 ui->option = *option;
 ui->menu = menu;
 ui->descriptor = desc;
 ui->stock_rows = *(const uint8_t **)(desc + 0x10);
 ui->stock_events = *(const native_event_t *const **)(desc + 0x18);
 ui->stock_callbacks = *(const uintptr_t **)(menu + 0x28);
 memcpy(&ui->rows[1], ui->stock_rows, RELEASE_ROWS * RELEASE_ROW_BYTES);
 memcpy(ui->rows[0], ui->stock_rows, RELEASE_ROW_BYTES);
 *(uint32_t *)(ui->rows[0] + 0x18) = RELEASE_WIDGET;
 for (unsigned row = 0; row <= RELEASE_ROWS; ++row) {
  const native_event_t *stock = ui->stock_events[release_quick_stock_row(row)];
  memcpy(ui->actions[row], stock, sizeof(ui->actions[row]));
  for (unsigned i = 0; i < RELEASE_EVENTS; ++i) {
   native_event_t *event = &ui->actions[row][i];
   if (event->event == 0x2b3 || event->event == 0x2b8 || event->event == 0x2db)
    event->callback = (uintptr_t)release_menu_select;
  }
  ui->events[row] = ui->actions[row];
 }
 memcpy(ui->callbacks, ui->stock_callbacks, sizeof(ui->callbacks));
 ui->callbacks[0] = (uintptr_t)release_menu_populate;


 STATE->release_ui = ui;
 *(void **)(desc + 0x10) = ui->rows;
 *(void **)(desc + 0x18) = ui->events;
 *(void **)(menu + 0x28) = ui->callbacks;
 *(uint16_t *)(desc + 0x20) = RELEASE_ROWS + 1;
 release_patch(RELEASE_QUICK_INIT, init_branch);
 release_patch(RELEASE_QUICK_DRAW_CALL, draw_branch);
 return Z63_OK;
}

static z63_status_t release_select(const z63_release_option_t *option, uint32_t selected)
{
 release_ui_state_t *ui = STATE->release_ui;
 if (!ui || ui->owner != option) return Z63_ERR_DENIED;
 if (selected > 1) return Z63_ERR_INVALID;
 if (selected) release_commit_single();
 release_notify(selected);
 return Z63_OK;
}

static z63_status_t release_detach(const z63_release_option_t *option)
{
 release_ui_state_t *ui = STATE->release_ui;
 if (!ui || ui->owner != option) return Z63_ERR_DENIED;
 if (native_selected(RELEASE_MENU) >= 0 || RELEASE_QUICK == RELEASE_QUICK_OBJECT)
  return Z63_ERR_BUSY;
 release_patch(RELEASE_QUICK_DRAW_CALL, RELEASE_DRAW_INSTRUCTION);
 release_patch(RELEASE_QUICK_INIT, RELEASE_INIT_INSTRUCTION);
 release_quick_restore();
 *(const void **)(ui->menu + 0x28) = ui->stock_callbacks;
 *(const void **)(ui->descriptor + 0x10) = ui->stock_rows;
 *(const void **)(ui->descriptor + 0x18) = ui->stock_events;
 *(uint16_t *)(ui->descriptor + 0x20) = RELEASE_ROWS;
 /* The OEM text cache can retain this buffer after the widget closes. */
 ui->owner = NULL;
 memset(&ui->option, 0, sizeof(ui->option));
 return Z63_OK;
}
