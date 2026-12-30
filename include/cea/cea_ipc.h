#ifndef CEA_IPC_H
#define CEA_IPC_H

/*
 * Lock-free single-producer / single-consumer shared-memory ring buffer
 * and IOCTL definitions for CEAccess drivers and user-mode daemon.
 */

#include "cea/cea_types.h"

#define CEA_RING_MAGIC 0x43454152U /* "CEAR" */
#define CEA_SHARED_MAGIC 0x43454153U /* "CEAS" */
#define CEA_DEFAULT_RING_CAPACITY (64U * 1024U)
#define CEA_MAX_OSM_RECORD_PAYLOAD 4096U

/* IOCTL codes for CEA0: stream driver (CTL_CODE compatible layout) */
#define CEA_FILE_DEVICE_ACCESS 0x8000U
#define CEA_MAKE_IOCTL(func) (((CEA_FILE_DEVICE_ACCESS) << 16) | ((func) << 2))

#define CEA_IOCTL_GET_VERSION       CEA_MAKE_IOCTL(0x801U)
#define CEA_IOCTL_SET_ENABLED       CEA_MAKE_IOCTL(0x802U)
#define CEA_IOCTL_BEGIN_GDI_CAPTURE CEA_MAKE_IOCTL(0x803U)
#define CEA_IOCTL_END_GDI_CAPTURE   CEA_MAKE_IOCTL(0x804U)
#define CEA_IOCTL_SET_STYLUS_MODE   CEA_MAKE_IOCTL(0x805U)
#define CEA_IOCTL_PING              CEA_MAKE_IOCTL(0x806U)

#define CEA_STYLUS_MODE_PASSTHROUGH 0U
#define CEA_STYLUS_MODE_EXPLORE     1U

#define CEA_SHARED_MEM_RING_NAME_A  "CEAccessOsmRing"
#define CEA_SHARED_MEM_STATE_NAME_A "CEAccessSharedState"
#define CEA_OSM_EVENT_NAME_A        "CEAccessOsmEvent"
#define CEA_DEVICE_PREFIX_A         "CEA0:"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CeaOsmEventType {
    CEA_OSM_EVT_NONE         = 0,
    CEA_OSM_EVT_WRAP         = 1,
    CEA_OSM_EVT_TEXT_OUT     = 2,
    CEA_OSM_EVT_BLIT_TRANSFER = 3,
    CEA_OSM_EVT_CLEAR_RECT   = 4,
    CEA_OSM_EVT_CARET_MOVE   = 5,
    CEA_OSM_EVT_FOCUS_CHANGE = 6,
    CEA_OSM_EVT_KEY_EVENT    = 7,
    CEA_OSM_EVT_TOUCH_EVENT  = 8,
    CEA_OSM_EVT_DC_CREATE    = 9,
    CEA_OSM_EVT_DC_DELETE    = 10
} CeaOsmEventType;

typedef struct CeaOsmEventHeader {
    cea_u16 type;          /* CeaOsmEventType */
    cea_u16 flags;         /* event-specific flags */
    cea_u32 payload_bytes; /* byte count immediately following header */
    cea_u32 seq;           /* monotonic sequence number */
    cea_u32 tick_ms;       /* timestamp in ms */
    cea_u32 hwnd;          /* window handle (truncated to 32-bit for CE) */
    cea_u32 hdc;           /* source or target device context handle */
    cea_u32 aux_hdc;       /* source hdc for BLIT_TRANSFER */
    CeaRect rect;          /* bounding rect or dst rect */
    CeaPoint aux_pt;       /* source origin for BLIT_TRANSFER or touch pt */
    cea_u32 fg_color;      /* text color / vkey */
    cea_u32 bg_color;      /* background color / scan code */
} CeaOsmEventHeader;

typedef struct CeaRingBufferHeader {
    cea_u32 magic;          /* CEA_RING_MAGIC */
    cea_u32 version;        /* CEA_PROTOCOL_VERSION */
    cea_u32 capacity;       /* byte capacity of data region (multiple of 4) */
    volatile cea_u32 head;  /* producer write offset [0, capacity) */
    volatile cea_u32 tail;  /* consumer read offset [0, capacity) */
    volatile cea_u32 seq;   /* monotonic sequence counter */
    volatile cea_u32 dropped; /* dropped events due to full ring */
    cea_u32 reserved;
} CeaRingBufferHeader;

typedef struct CeaSharedState {
    cea_u32 magic;
    cea_u32 version;
    volatile cea_u32 enabled;
    volatile cea_u32 gdi_capture_active;
    volatile cea_u32 gdi_capture_hwnd;
    volatile cea_u32 stylus_mode;
    volatile cea_u32 focus_hwnd;
    volatile cea_u32 caret_x;
    volatile cea_u32 caret_y;
    volatile cea_u32 active_modifiers;
} CeaSharedState;

typedef struct CeaRingBuffer {
    CeaRingBufferHeader* hdr;
    cea_u8* data;
} CeaRingBuffer;

cea_bool cea_ring_init(CeaRingBuffer* rb, void* mem, size_t total_bytes);
cea_bool cea_ring_attach(CeaRingBuffer* rb, void* mem, size_t total_bytes);
cea_bool cea_ring_write(CeaRingBuffer* rb,
                        const CeaOsmEventHeader* hdr,
                        const void* payload);
cea_bool cea_ring_read(CeaRingBuffer* rb,
                       CeaOsmEventHeader* out_hdr,
                       void* out_payload,
                       size_t out_payload_cap,
                       size_t* out_payload_bytes);
cea_bool cea_ring_is_empty(const CeaRingBuffer* rb);
cea_u32 cea_ring_dropped_count(const CeaRingBuffer* rb);

#ifdef __cplusplus
}
#endif

#endif /* CEA_IPC_H */
