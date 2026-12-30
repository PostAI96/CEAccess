#ifndef CEA_OSM_H
#define CEA_OSM_H

/*
 * Persistent Off-Screen Model (OSM) and Review Cursor.
 * Tracks per-HDC memory surfaces, clips/evicts overwritten rectangles,
 * transfers text runs across BitBlt calls, and groups runs into screen lines.
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"
#include "cea/cea_ipc.h"
#include <vector>

#ifdef __cplusplus

namespace cea {

struct OsmTextRun {
    cea_u32 hwnd;
    cea_u32 hdc;
    CeaRect rect;
    WString text;
    cea_u32 fg_color;
    cea_u32 bg_color;
    cea_u32 seq;
};

struct OsmLine {
    cea_i32 baseline_y;
    CeaRect bounds;
    WString text;
    std::vector<OsmTextRun> runs;
};

struct OsmSurface {
    cea_u32 hdc;
    bool is_memory_dc;
    std::vector<OsmTextRun> runs;
};

class OsmModel {
public:
    OsmModel();

    void Clear();
    void ClearSurface(cea_u32 hdc);

    void RegisterMemoryDC(cea_u32 hdc, bool is_memory);
    void DeleteDC(cea_u32 hdc);

    void OnTextOut(cea_u32 hwnd,
                   cea_u32 hdc,
                   const CeaRect& rect,
                   const WString& text,
                   cea_u32 fg_color = 0,
                   cea_u32 bg_color = 0x00FFFFFFU);

    void OnClearRect(cea_u32 hdc, const CeaRect& rect);

    /*
     * Transfers text runs from src_hdc (within src_rect) to dst_hdc
     * translated to (dst_rect.left, dst_rect.top).
     */
    void OnBitBlt(cea_u32 dst_hwnd,
                  cea_u32 dst_hdc,
                  const CeaRect& dst_rect,
                  cea_u32 src_hdc,
                  const CeaPoint& src_origin);

    void ApplyEvent(const CeaOsmEventHeader& hdr, const void* payload);

    std::vector<OsmTextRun> QueryRunsInRect(const CeaRect& rect,
                                            cea_u32 hwnd_filter = 0) const;
    std::vector<OsmLine> QueryLinesInRect(const CeaRect& rect,
                                          cea_u32 hwnd_filter = 0,
                                          cea_i32 y_tolerance = 6) const;
    WString GetTextInRect(const CeaRect& rect,
                          cea_u32 hwnd_filter = 0,
                          cea_i32 y_tolerance = 6) const;

    size_t GetScreenRunCount() const;
    size_t GetSurfaceCount() const;

private:
    OsmSurface* FindOrCreateSurface(cea_u32 hdc, bool is_screen);
    OsmSurface* FindSurface(cea_u32 hdc);
    void EvictIntersecting(std::vector<OsmTextRun>& runs, const CeaRect& rect);

    OsmSurface screen_;
    std::vector<OsmSurface> mem_surfaces_;
    cea_u32 next_seq_;
    size_t max_runs_per_surface_;
};

class ReviewCursor {
public:
    explicit ReviewCursor(const OsmModel* osm);

    void Refresh(const CeaRect& scope_rect, cea_u32 hwnd_filter = 0);
    bool HasContent() const;

    bool MoveToTop();
    bool MoveToBottom();
    bool MoveLineUp();
    bool MoveLineDown();
    bool MoveNextWord();
    bool MovePrevWord();
    bool MoveNextChar();
    bool MovePrevChar();

    WString GetCurrentLine() const;
    WString GetCurrentWord() const;
    WString GetCurrentChar() const;
    CeaPoint GetCurrentPoint() const;
    size_t GetLineIndex() const;
    size_t GetLineCount() const;

private:
    const OsmModel* osm_;
    std::vector<OsmLine> lines_;
    size_t line_idx_;
    size_t char_idx_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_OSM_H */
