static void frame_configure(void);
static int frame_apply(uint32_t preset);
#define VIDEO_ICON_FIRST 0xf100u
#define VIDEO_STANDBY_FIRST 0xf200u
#define VIDEO_FRAME_PICKER 0x66fu
#define VIDEO_TITLE_FIRST 0xf400u
#define VIDEO_UI_CAPACITY 67u
#define VIDEO_UI_WIDGET_CAPACITY 192u
#define VIDEO_PICKER_TITLE 0x2229u

typedef struct video_icon_resource {
 const uint8_t *png;
 uint32_t size;
} video_icon_resource_t;


typedef struct video_ui_row {
 uint32_t key, kind, resource, length;
 uintptr_t payload;
} video_ui_row_t;

typedef struct video_ui_widget {
 uint32_t identifier, kind;
 const video_ui_row_t *rows;
 uint32_t count, reserved;
} video_ui_widget_t;

typedef struct video_ui_state {
 uint32_t stock_count, added_count, codec;
 video_ui_widget_t widget;
 video_ui_row_t *rows;
 video_ui_widget_t title;
 video_ui_row_t *title_rows;
} video_ui_state_t;

#define VIDEO_UI (&STATE->video)
#define VIDEO_UI_CATEGORY (*(volatile uint32_t *)0xa03488638ULL)
#define VIDEO_UI_COUNT (*(volatile uint16_t *)0xa0348863cULL)
#define VIDEO_UI_ROWS ((volatile uint32_t (*)[2])0xa03488640ULL)
#define VIDEO_UI_CURSOR (*(volatile uint16_t *)0xa034885a8ULL)
#define VIDEO_UI_HIGHLIGHT (*(volatile uint16_t *)0xa034885acULL)
#define VIDEO_UI_COMMITTED (*(volatile uint16_t *)0xa0348885cULL)
#define VIDEO_UI_PAGE_WIDTH (*(const volatile uint16_t *)0xa0348886cULL)

_Static_assert(sizeof(video_ui_state_t) <= 0x100u, "video picker RAM allocation");

