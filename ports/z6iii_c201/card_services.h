#ifndef C201_CARD_SERVICES_H
#define C201_CARD_SERVICES_H
#include "z63rt_platform_abi.h"
z63_status_t c201_services_prepare(const z63rt_loader_t *, z63_c201_bindings_t *);
z63_status_t font_ext_apply(uint32_t enable);
const z63_api_t *c201_services_begin(const z63_api_t *, const z63_loaded_module_t *);
int c201_services_end(int);
__attribute__((visibility("hidden"))) z63_status_t c201_services_publish(void);
void c201_clear_stale_hooks(void);
#endif
