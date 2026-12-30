#include "cea/cea_osm.h"
#include <algorithm>
#include <stdlib.h>

namespace cea {

static bool RunLeftLess(const OsmTextRun& a, const OsmTextRun& b) {
    if (a.rect.left != b.rect.left) {
        return a.rect.left < b.rect.left;
    }
    return a.seq < b.seq;
}

static bool LineTopLess(const OsmLine& a, const OsmLine& b) {
    return a.baseline_y < b.baseline_y;
}

static bool RunTopLess(const OsmTextRun& a, const OsmTextRun& b) {
    if (a.rect.top != b.rect.top) {
        return a.rect.top < b.rect.top;
    }
    return a.rect.left < b.rect.left;
}

OsmModel::OsmModel()
    : next_seq_(1U),
      max_runs_per_surface_(512U) {
    screen_.hdc = 0;
    screen_.is_memory_dc = false;
}

void OsmModel::Clear() {
    screen_.runs.clear();
    mem_surfaces_.clear();
}

void OsmModel::ClearSurface(cea_u32 hdc) {
    OsmSurface* s = FindSurface(hdc);
    if (s != 0) {
        s->runs.clear();
    }
}

void OsmModel::RegisterMemoryDC(cea_u32 hdc, bool is_memory) {
    if (hdc == 0) {
        return;
    }
    for (size_t i = 0; i < mem_surfaces_.size(); ++i) {
        if (mem_surfaces_[i].hdc == hdc) {
            mem_surfaces_[i].is_memory_dc = is_memory;
            return;
        }
    }
    if (is_memory) {
        OsmSurface s;
        s.hdc = hdc;
        s.is_memory_dc = true;
        mem_surfaces_.push_back(s);
    }
}

void OsmModel::DeleteDC(cea_u32 hdc) {
    for (size_t i = 0; i < mem_surfaces_.size(); ++i) {
        if (mem_surfaces_[i].hdc == hdc) {
            mem_surfaces_.erase(mem_surfaces_.begin() + (ptrdiff_t)i);
            return;
        }
    }
}

OsmSurface* OsmModel::FindSurface(cea_u32 hdc) {
    for (size_t i = 0; i < mem_surfaces_.size(); ++i) {
        if (mem_surfaces_[i].hdc == hdc) {
            return &mem_surfaces_[i];
        }
    }
    return &screen_;
}

OsmSurface* OsmModel::FindOrCreateSurface(cea_u32 hdc, bool is_screen) {
    if (is_screen || hdc == 0) {
        return &screen_;
    }
    for (size_t i = 0; i < mem_surfaces_.size(); ++i) {
        if (mem_surfaces_[i].hdc == hdc) {
            return &mem_surfaces_[i];
        }
    }
    return &screen_;
}

void OsmModel::EvictIntersecting(std::vector<OsmTextRun>& runs, const CeaRect& rect) {
    if (cea_rect_is_empty(&rect)) {
        return;
    }
    size_t write_idx = 0;
    for (size_t i = 0; i < runs.size(); ++i) {
        if (!cea_rect_intersects(&runs[i].rect, &rect)) {
            if (write_idx != i) {
                runs[write_idx] = runs[i];
            }
            ++write_idx;
        }
    }
    runs.resize(write_idx);
}

void OsmModel::OnTextOut(cea_u32 hwnd,
                         cea_u32 hdc,
                         const CeaRect& rect,
                         const WString& text,
                         cea_u32 fg_color,
                         cea_u32 bg_color) {
    if (text.empty()) {
        return;
    }
    OsmSurface* s = FindSurface(hdc);
    EvictIntersecting(s->runs, rect);

    OsmTextRun run;
    run.hwnd = hwnd;
    run.hdc = hdc;
    run.rect = rect;
    run.text = text;
    run.fg_color = fg_color;
    run.bg_color = bg_color;
    run.seq = next_seq_++;

    s->runs.push_back(run);
    if (s->runs.size() > max_runs_per_surface_) {
        s->runs.erase(s->runs.begin());
    }
}

void OsmModel::OnClearRect(cea_u32 hdc, const CeaRect& rect) {
    OsmSurface* s = FindSurface(hdc);
    EvictIntersecting(s->runs, rect);
}

void OsmModel::OnBitBlt(cea_u32 dst_hwnd,
                        cea_u32 dst_hdc,
                        const CeaRect& dst_rect,
                        cea_u32 src_hdc,
                        const CeaPoint& src_origin) {
    if (cea_rect_is_empty(&dst_rect)) {
        return;
    }
    OsmSurface* src = 0;
    for (size_t i = 0; i < mem_surfaces_.size(); ++i) {
        if (mem_surfaces_[i].hdc == src_hdc) {
            src = &mem_surfaces_[i];
            break;
        }
    }
    if (src == 0) {
        return;
    }
    OsmSurface* dst = FindSurface(dst_hdc);
    if (dst == src) {
        return;
    }

    CeaRect src_rect;
    src_rect.left = src_origin.x;
    src_rect.top = src_origin.y;
    src_rect.right = src_origin.x + (dst_rect.right - dst_rect.left);
    src_rect.bottom = src_origin.y + (dst_rect.bottom - dst_rect.top);

    EvictIntersecting(dst->runs, dst_rect);

    cea_i32 dx = dst_rect.left - src_origin.x;
    cea_i32 dy = dst_rect.top - src_origin.y;
    for (size_t i = 0; i < src->runs.size(); ++i) {
        const OsmTextRun& sr = src->runs[i];
        CeaRect inter;
        if (cea_rect_intersection(&sr.rect, &src_rect, &inter)) {
            OsmTextRun copy = sr;
            copy.hwnd = dst_hwnd;
            copy.hdc = dst_hdc;
            copy.rect.left = inter.left + dx;
            copy.rect.top = inter.top + dy;
            copy.rect.right = inter.right + dx;
            copy.rect.bottom = inter.bottom + dy;
            copy.seq = next_seq_++;
            dst->runs.push_back(copy);
        }
    }
}

void OsmModel::ApplyEvent(const CeaOsmEventHeader& hdr, const void* payload) {
    switch (hdr.type) {
        case CEA_OSM_EVT_TEXT_OUT: {
            if (payload != 0 && hdr.payload_bytes >= sizeof(cea_wch)) {
                size_t chars = hdr.payload_bytes / sizeof(cea_wch);
                WString text((const cea_wch*)payload, chars);
                /* Strip trailing NUL if included */
                while (!text.empty() && text[text.size() - 1] == 0) {
                    text.erase(text.size() - 1);
                }
                OnTextOut(hdr.hwnd, hdr.hdc, hdr.rect, text, hdr.fg_color, hdr.bg_color);
            }
            break;
        }
        case CEA_OSM_EVT_CLEAR_RECT:
            OnClearRect(hdr.hdc, hdr.rect);
            break;
        case CEA_OSM_EVT_BLIT_TRANSFER:
            OnBitBlt(hdr.hwnd, hdr.hdc, hdr.rect, hdr.aux_hdc, hdr.aux_pt);
            break;
        case CEA_OSM_EVT_DC_CREATE:
            RegisterMemoryDC(hdr.hdc, hdr.flags != 0);
            break;
        case CEA_OSM_EVT_DC_DELETE:
            DeleteDC(hdr.hdc);
            break;
        default:
            break;
    }
}

std::vector<OsmTextRun> OsmModel::QueryRunsInRect(const CeaRect& rect,
                                                  cea_u32 hwnd_filter) const {
    std::vector<OsmTextRun> out;
    for (size_t i = 0; i < screen_.runs.size(); ++i) {
        const OsmTextRun& r = screen_.runs[i];
        if (hwnd_filter != 0 && r.hwnd != hwnd_filter) {
            continue;
        }
        if (cea_rect_is_empty(&rect) || cea_rect_intersects(&r.rect, &rect)) {
            out.push_back(r);
        }
    }
    std::sort(out.begin(), out.end(), RunTopLess);
    return out;
}

std::vector<OsmLine> OsmModel::QueryLinesInRect(const CeaRect& rect,
                                                cea_u32 hwnd_filter,
                                                cea_i32 y_tolerance) const {
    std::vector<OsmTextRun> runs = QueryRunsInRect(rect, hwnd_filter);
    std::vector<OsmLine> lines;
    if (y_tolerance < 0) {
        y_tolerance = 0;
    }

    for (size_t i = 0; i < runs.size(); ++i) {
        const OsmTextRun& r = runs[i];
        size_t target = lines.size();
        for (size_t l = 0; l < lines.size(); ++l) {
            cea_i32 diff = r.rect.top - lines[l].baseline_y;
            if (diff < 0) diff = -diff;
            if (diff <= y_tolerance) {
                target = l;
                break;
            }
        }
        if (target == lines.size()) {
            OsmLine line;
            line.baseline_y = r.rect.top;
            line.bounds = r.rect;
            line.runs.push_back(r);
            lines.push_back(line);
        } else {
            OsmLine& line = lines[target];
            line.runs.push_back(r);
            if (r.rect.left < line.bounds.left) line.bounds.left = r.rect.left;
            if (r.rect.top < line.bounds.top) line.bounds.top = r.rect.top;
            if (r.rect.right > line.bounds.right) line.bounds.right = r.rect.right;
            if (r.rect.bottom > line.bounds.bottom) line.bounds.bottom = r.rect.bottom;
        }
    }

    std::sort(lines.begin(), lines.end(), LineTopLess);
    for (size_t l = 0; l < lines.size(); ++l) {
        std::sort(lines[l].runs.begin(), lines[l].runs.end(), RunLeftLess);
        WString joined;
        for (size_t r = 0; r < lines[l].runs.size(); ++r) {
            if (r > 0) {
                joined.push_back((cea_wch)' ');
            }
            joined.append(lines[l].runs[r].text);
        }
        lines[l].text = joined;
    }
    return lines;
}

WString OsmModel::GetTextInRect(const CeaRect& rect,
                                cea_u32 hwnd_filter,
                                cea_i32 y_tolerance) const {
    std::vector<OsmLine> lines = QueryLinesInRect(rect, hwnd_filter, y_tolerance);
    WString out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out.push_back((cea_wch)'\n');
        }
        out.append(lines[i].text);
    }
    return out;
}

size_t OsmModel::GetScreenRunCount() const {
    return screen_.runs.size();
}

size_t OsmModel::GetSurfaceCount() const {
    return 1U + mem_surfaces_.size();
}

/* ---- ReviewCursor ---- */

ReviewCursor::ReviewCursor(const OsmModel* osm)
    : osm_(osm),
      line_idx_(0),
      char_idx_(0) {}

void ReviewCursor::Refresh(const CeaRect& scope_rect, cea_u32 hwnd_filter) {
    lines_.clear();
    line_idx_ = 0;
    char_idx_ = 0;
    if (osm_ != 0) {
        lines_ = osm_->QueryLinesInRect(scope_rect, hwnd_filter);
    }
}

bool ReviewCursor::HasContent() const {
    return !lines_.empty();
}

bool ReviewCursor::MoveToTop() {
    if (lines_.empty()) return false;
    line_idx_ = 0;
    char_idx_ = 0;
    return true;
}

bool ReviewCursor::MoveToBottom() {
    if (lines_.empty()) return false;
    line_idx_ = lines_.size() - 1;
    char_idx_ = 0;
    return true;
}

bool ReviewCursor::MoveLineUp() {
    if (lines_.empty() || line_idx_ == 0) return false;
    --line_idx_;
    if (char_idx_ >= lines_[line_idx_].text.size()) {
        char_idx_ = 0;
    }
    return true;
}

bool ReviewCursor::MoveLineDown() {
    if (lines_.empty() || line_idx_ + 1 >= lines_.size()) return false;
    ++line_idx_;
    if (char_idx_ >= lines_[line_idx_].text.size()) {
        char_idx_ = 0;
    }
    return true;
}

static bool IsReviewSpace(cea_wch ch) {
    return ch == ' ' || ch == '\t';
}

bool ReviewCursor::MoveNextWord() {
    if (lines_.empty()) return false;
    const WString& t = lines_[line_idx_].text;
    size_t p = char_idx_;
    while (p < t.size() && !IsReviewSpace(t[p])) ++p;
    while (p < t.size() && IsReviewSpace(t[p])) ++p;
    if (p < t.size()) {
        char_idx_ = p;
        return true;
    }
    if (line_idx_ + 1 < lines_.size()) {
        ++line_idx_;
        char_idx_ = 0;
        return true;
    }
    return false;
}

bool ReviewCursor::MovePrevWord() {
    if (lines_.empty()) return false;
    size_t p = char_idx_;
    if (p == 0) {
        if (line_idx_ == 0) return false;
        --line_idx_;
        p = lines_[line_idx_].text.size();
    }
    const WString& ct = lines_[line_idx_].text;
    while (p > 0 && IsReviewSpace(ct[p - 1])) --p;
    while (p > 0 && !IsReviewSpace(ct[p - 1])) --p;
    char_idx_ = p;
    return true;
}

bool ReviewCursor::MoveNextChar() {
    if (lines_.empty()) return false;
    if (char_idx_ + 1 < lines_[line_idx_].text.size()) {
        ++char_idx_;
        return true;
    }
    return false;
}

bool ReviewCursor::MovePrevChar() {
    if (lines_.empty() || char_idx_ == 0) return false;
    --char_idx_;
    return true;
}

WString ReviewCursor::GetCurrentLine() const {
    if (line_idx_ >= lines_.size()) return WString();
    return lines_[line_idx_].text;
}

WString ReviewCursor::GetCurrentWord() const {
    if (line_idx_ >= lines_.size()) return WString();
    const WString& t = lines_[line_idx_].text;
    if (char_idx_ >= t.size()) return WString();
    size_t s = char_idx_;
    while (s > 0 && !IsReviewSpace(t[s - 1])) --s;
    size_t e = s;
    while (e < t.size() && !IsReviewSpace(t[e])) ++e;
    return t.substr(s, e - s);
}

WString ReviewCursor::GetCurrentChar() const {
    if (line_idx_ >= lines_.size()) return WString();
    const WString& t = lines_[line_idx_].text;
    if (char_idx_ >= t.size()) return WString();
    return t.substr(char_idx_, 1);
}

CeaPoint ReviewCursor::GetCurrentPoint() const {
    CeaPoint pt;
    pt.x = 0;
    pt.y = 0;
    if (line_idx_ < lines_.size()) {
        pt.x = (lines_[line_idx_].bounds.left + lines_[line_idx_].bounds.right) / 2;
        pt.y = (lines_[line_idx_].bounds.top + lines_[line_idx_].bounds.bottom) / 2;
    }
    return pt;
}

size_t ReviewCursor::GetLineIndex() const {
    return line_idx_;
}

size_t ReviewCursor::GetLineCount() const {
    return lines_.size();
}

} /* namespace cea */
