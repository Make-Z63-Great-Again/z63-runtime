typedef struct {
 native_list_t lists[2];
 z63_grid_ui_registration_t registration;
 uint32_t source[2][32],preview[32],menu_index[2],widgets[2][32];
 uintptr_t stock_populate[2],stock_select[2];
 const void *stock_callbacks[2];
 char labels[32][96];uint32_t published;
} grid_adapter_t;
