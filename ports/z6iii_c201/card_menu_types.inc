/* Generic native list storage. All visible row text arrives from modules. */
#define NATIVE_LIST_ROWS 32u
#define NATIVE_MENU_CAPACITY 32u
#define NATIVE_LIST_FIRST 0x7100u
#define NATIVE_DYNAMIC_FIRST 0x7030u
#define NATIVE_DYNAMIC_COUNT 3u
#define NATIVE_DYNAMIC_END (NATIVE_DYNAMIC_FIRST+NATIVE_DYNAMIC_COUNT)
#define NATIVE_ROOT_ID 0x7000u
typedef struct {
 uint8_t menu[0x60],descriptor[0x50],rows[NATIVE_LIST_ROWS][0x2c];
 const native_event_t *events[NATIVE_LIST_ROWS];
 native_event_t actions[NATIVE_LIST_ROWS][16];
 uintptr_t callbacks[5];
 uint16_t title[112],labels[NATIVE_LIST_ROWS][112];
 uint32_t count;
} native_list_t;
