#include "cea/cea_ipc.h"
#include <string.h>

static cea_u32 cea_align4(cea_u32 n) {
    return (n + 3U) & ~3U;
}

extern "C" {

cea_bool cea_ring_init(CeaRingBuffer* rb, void* mem, size_t total_bytes) {
    cea_u32 cap;
    if (rb == 0 || mem == 0) {
        return CEA_FALSE;
    }
    if (total_bytes <= sizeof(CeaRingBufferHeader) + sizeof(CeaOsmEventHeader) * 2U) {
        return CEA_FALSE;
    }
    cap = (cea_u32)(total_bytes - sizeof(CeaRingBufferHeader));
    cap &= ~3U;

    rb->hdr = (CeaRingBufferHeader*)mem;
    rb->data = (cea_u8*)mem + sizeof(CeaRingBufferHeader);
    memset(rb->hdr, 0, sizeof(CeaRingBufferHeader));
    rb->hdr->magic = CEA_RING_MAGIC;
    rb->hdr->version = CEA_PROTOCOL_VERSION;
    rb->hdr->capacity = cap;
    rb->hdr->head = 0;
    rb->hdr->tail = 0;
    rb->hdr->seq = 1;
    rb->hdr->dropped = 0;
    return CEA_TRUE;
}

cea_bool cea_ring_attach(CeaRingBuffer* rb, void* mem, size_t total_bytes) {
    CeaRingBufferHeader* hdr;
    if (rb == 0 || mem == 0 || total_bytes <= sizeof(CeaRingBufferHeader)) {
        return CEA_FALSE;
    }
    hdr = (CeaRingBufferHeader*)mem;
    if (hdr->magic != CEA_RING_MAGIC || hdr->version != CEA_PROTOCOL_VERSION) {
        return CEA_FALSE;
    }
    if (hdr->capacity == 0 || (hdr->capacity & 3U) != 0) {
        return CEA_FALSE;
    }
    if (sizeof(CeaRingBufferHeader) + (size_t)hdr->capacity > total_bytes) {
        return CEA_FALSE;
    }
    rb->hdr = hdr;
    rb->data = (cea_u8*)mem + sizeof(CeaRingBufferHeader);
    return CEA_TRUE;
}

cea_bool cea_ring_write(CeaRingBuffer* rb,
                        const CeaOsmEventHeader* hdr,
                        const void* payload) {
    cea_u32 cap;
    cea_u32 head;
    cea_u32 tail;
    cea_u32 payload_aligned;
    cea_u32 rec_size;
    cea_u32 free_bytes;
    CeaOsmEventHeader stamped;

    if (rb == 0 || rb->hdr == 0 || hdr == 0) {
        return CEA_FALSE;
    }
    if (hdr->payload_bytes > CEA_MAX_OSM_RECORD_PAYLOAD) {
        rb->hdr->dropped = rb->hdr->dropped + 1U;
        return CEA_FALSE;
    }
    if (hdr->payload_bytes > 0 && payload == 0) {
        return CEA_FALSE;
    }

    cap = rb->hdr->capacity;
    head = rb->hdr->head;
    tail = rb->hdr->tail;
    payload_aligned = cea_align4(hdr->payload_bytes);
    rec_size = (cea_u32)sizeof(CeaOsmEventHeader) + payload_aligned;

    if (rec_size >= cap) {
        rb->hdr->dropped = rb->hdr->dropped + 1U;
        return CEA_FALSE;
    }

    /* Check if record fits contiguously before end of buffer */
    if (head >= tail) {
        cea_u32 space_end = cap - head;
        if (space_end < rec_size) {
            /* Need to wrap to offset 0; ensure tail > rec_size */
            if (tail <= rec_size) {
                rb->hdr->dropped = rb->hdr->dropped + 1U;
                return CEA_FALSE;
            }
            if (space_end >= sizeof(CeaOsmEventHeader)) {
                CeaOsmEventHeader wrap;
                memset(&wrap, 0, sizeof(wrap));
                wrap.type = (cea_u16)CEA_OSM_EVT_WRAP;
                memcpy(rb->data + head, &wrap, sizeof(wrap));
            }
            head = 0;
        } else if (head == tail && tail == 0 && space_end == rec_size) {
            /* Must keep at least 1 slot distinguishing full vs empty */
            rb->hdr->dropped = rb->hdr->dropped + 1U;
            return CEA_FALSE;
        }
    } else {
        free_bytes = tail - head;
        if (free_bytes <= rec_size) {
            rb->hdr->dropped = rb->hdr->dropped + 1U;
            return CEA_FALSE;
        }
    }

    stamped = *hdr;
    stamped.seq = rb->hdr->seq;
    rb->hdr->seq = rb->hdr->seq + 1U;

    memcpy(rb->data + head, &stamped, sizeof(CeaOsmEventHeader));
    if (hdr->payload_bytes > 0) {
        memcpy(rb->data + head + sizeof(CeaOsmEventHeader), payload, hdr->payload_bytes);
        if (payload_aligned > hdr->payload_bytes) {
            memset(rb->data + head + sizeof(CeaOsmEventHeader) + hdr->payload_bytes,
                   0,
                   payload_aligned - hdr->payload_bytes);
        }
    }

    head += rec_size;
    if (head >= cap) {
        head = 0;
    }
    rb->hdr->head = head;
    return CEA_TRUE;
}

cea_bool cea_ring_read(CeaRingBuffer* rb,
                       CeaOsmEventHeader* out_hdr,
                       void* out_payload,
                       size_t out_payload_cap,
                       size_t* out_payload_bytes) {
    cea_u32 cap;
    cea_u32 head;
    cea_u32 tail;
    CeaOsmEventHeader tmp;
    cea_u32 payload_aligned;
    cea_u32 rec_size;

    if (rb == 0 || rb->hdr == 0 || out_hdr == 0) {
        return CEA_FALSE;
    }

    cap = rb->hdr->capacity;
    for (;;) {
        head = rb->hdr->head;
        tail = rb->hdr->tail;
        if (head == tail) {
            return CEA_FALSE;
        }

        if (cap - tail < sizeof(CeaOsmEventHeader)) {
            rb->hdr->tail = 0;
            continue;
        }

        memcpy(&tmp, rb->data + tail, sizeof(CeaOsmEventHeader));
        if (tmp.type == (cea_u16)CEA_OSM_EVT_WRAP) {
            rb->hdr->tail = 0;
            continue;
        }

        payload_aligned = cea_align4(tmp.payload_bytes);
        rec_size = (cea_u32)sizeof(CeaOsmEventHeader) + payload_aligned;
        if (tail + rec_size > cap) {
            /* Corrupt frame: resync to head */
            rb->hdr->tail = head;
            return CEA_FALSE;
        }

        *out_hdr = tmp;
        if (out_payload_bytes != 0) {
            *out_payload_bytes = tmp.payload_bytes;
        }
        if (tmp.payload_bytes > 0 && out_payload != 0 && out_payload_cap > 0) {
            size_t to_copy = tmp.payload_bytes;
            if (to_copy > out_payload_cap) {
                to_copy = out_payload_cap;
            }
            memcpy(out_payload, rb->data + tail + sizeof(CeaOsmEventHeader), to_copy);
        }

        tail += rec_size;
        if (tail >= cap) {
            tail = 0;
        }
        rb->hdr->tail = tail;
        return CEA_TRUE;
    }
}

cea_bool cea_ring_is_empty(const CeaRingBuffer* rb) {
    if (rb == 0 || rb->hdr == 0) {
        return CEA_TRUE;
    }
    return (rb->hdr->head == rb->hdr->tail) ? CEA_TRUE : CEA_FALSE;
}

cea_u32 cea_ring_dropped_count(const CeaRingBuffer* rb) {
    if (rb == 0 || rb->hdr == 0) {
        return 0;
    }
    return rb->hdr->dropped;
}

} /* extern "C" */
