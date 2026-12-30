#include "cea/cea_speech.h"
#include <stdio.h>
#include <string.h>

namespace cea {

static bool IsWordBoundaryChar(cea_wch c) {
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
            c == ',' || c == '.' || c == ';' || c == ':' ||
            c == '!' || c == '?' || c == '(' || c == ')' ||
            c == '[' || c == ']' || c == '"' || c == '\'' ||
            c == '/' || c == '\\' || c == '-');
}

void CeaUserDict::Clear() {
    entries_.clear();
}

void CeaUserDict::AddEntry(const WString& key, const WString& value) {
    WString k = wtrim_copy(key);
    WString v = wtrim_copy(value);
    if (k.empty()) {
        return;
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (wequals_icase(entries_[i].key, k)) {
            entries_[i].value = v;
            return;
        }
    }
    CeaUserDictEntry e;
    e.key = k;
    e.value = v;
    entries_.push_back(e);
}

bool CeaUserDict::LoadFromUtf8Text(const char* text) {
    if (text == 0) {
        return false;
    }
    std::string data(text);
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) {
            nl = data.size();
        }
        std::string line = data.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line[line.size() - 1] == '\r') {
            line.erase(line.size() - 1);
        }
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            continue;
        }
        WString key = wfrom_utf8(line.substr(0, eq).c_str());
        WString val = wfrom_utf8(line.substr(eq + 1).c_str());
        AddEntry(key, val);
    }
    return true;
}

bool CeaUserDict::LoadFromFile(const char* path) {
    if (path == 0) {
        return false;
    }
    FILE* f = fopen(path, "rb");
    if (f == 0) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 1024 * 1024) {
        fclose(f);
        return false;
    }
    std::string buf((size_t)sz, '\0');
    size_t got = fread(&buf[0], 1, (size_t)sz, f);
    fclose(f);
    buf.resize(got);
    /* Strip UTF-8 BOM if present */
    if (buf.size() >= 3 &&
        (cea_u8)buf[0] == 0xEF &&
        (cea_u8)buf[1] == 0xBB &&
        (cea_u8)buf[2] == 0xBF) {
        buf.erase(0, 3);
    }
    return LoadFromUtf8Text(buf.c_str());
}

WString CeaUserDict::Apply(const WString& input) const {
    if (entries_.empty() || input.empty()) {
        return input;
    }
    WString out;
    out.reserve(input.size());
    size_t i = 0;
    while (i < input.size()) {
        bool matched = false;
        for (size_t e = 0; e < entries_.size(); ++e) {
            const WString& k = entries_[e].key;
            if (k.empty() || i + k.size() > input.size()) {
                continue;
            }
            bool left_ok = (i == 0) || IsWordBoundaryChar(input[i - 1]);
            bool right_ok = (i + k.size() == input.size()) ||
                            IsWordBoundaryChar(input[i + k.size()]);
            if (left_ok && right_ok &&
                cea_wnicmp(input.c_str() + i, k.c_str(), k.size()) == 0) {
                out.append(entries_[e].value);
                i += k.size();
                matched = true;
                break;
            }
        }
        if (!matched) {
            out.push_back(input[i++]);
        }
    }
    return out;
}

size_t CeaUserDict::Size() const {
    return entries_.size();
}

TextNormalizer::TextNormalizer() : punct_level_(CEA_PUNCT_SOME) {}

void TextNormalizer::SetPunctuationLevel(CeaPunctuationLevel level) {
    punct_level_ = level;
}

CeaPunctuationLevel TextNormalizer::GetPunctuationLevel() const {
    return punct_level_;
}

CeaUserDict& TextNormalizer::UserDict() {
    return dict_;
}

const CeaUserDict& TextNormalizer::UserDict() const {
    return dict_;
}

const char* TextNormalizer::PhoneticWordForAscii(char ch) {
    char c = ch;
    if (c >= 'A' && c <= 'Z') {
        c = (char)(c + ('a' - 'A'));
    }
    switch (c) {
        case 'a': return "alpha";
        case 'b': return "bravo";
        case 'c': return "charlie";
        case 'd': return "delta";
        case 'e': return "echo";
        case 'f': return "foxtrot";
        case 'g': return "golf";
        case 'h': return "hotel";
        case 'i': return "india";
        case 'j': return "juliet";
        case 'k': return "kilo";
        case 'l': return "lima";
        case 'm': return "mike";
        case 'n': return "november";
        case 'o': return "oscar";
        case 'p': return "papa";
        case 'q': return "quebec";
        case 'r': return "romeo";
        case 's': return "sierra";
        case 't': return "tango";
        case 'u': return "uniform";
        case 'v': return "victor";
        case 'w': return "whiskey";
        case 'x': return "x-ray";
        case 'y': return "yankee";
        case 'z': return "zulu";
        case '0': return "zero";
        case '1': return "one";
        case '2': return "two";
        case '3': return "three";
        case '4': return "four";
        case '5': return "five";
        case '6': return "six";
        case '7': return "seven";
        case '8': return "eight";
        case '9': return "nine";
        case ' ': return "space";
        default: return 0;
    }
}

const char* TextNormalizer::PunctuationName(cea_wch ch, CeaPunctuationLevel level) {
    if (level == CEA_PUNCT_NONE) {
        return 0;
    }
    /* SOME: common symbols meaningful in UI/email/URLs */
    if (level >= CEA_PUNCT_SOME) {
        switch (ch) {
            case '@': return "at";
            case '#': return "hash";
            case '$': return "dollar";
            case '%': return "percent";
            case '&': return "ampersand";
            case '*': return "star";
            case '+': return "plus";
            case '=': return "equals";
            default: break;
        }
    }
    /* MOST: brackets, slashes, pipes, underscores */
    if (level >= CEA_PUNCT_MOST) {
        switch (ch) {
            case '/': return "slash";
            case '\\': return "backslash";
            case '_': return "underscore";
            case '-': return "dash";
            case '(': return "left paren";
            case ')': return "right paren";
            case '[': return "left bracket";
            case ']': return "right bracket";
            case '{': return "left brace";
            case '}': return "right brace";
            case '<': return "less than";
            case '>': return "greater than";
            case '|': return "bar";
            case '~': return "tilde";
            case '^': return "caret";
            case '`': return "grave";
            default: break;
        }
    }
    /* ALL: sentence punctuation */
    if (level >= CEA_PUNCT_ALL) {
        switch (ch) {
            case '.': return "dot";
            case ',': return "comma";
            case ';': return "semicolon";
            case ':': return "colon";
            case '!': return "bang";
            case '?': return "question";
            case '"': return "quote";
            case '\'': return "apostrophe";
            default: break;
        }
    }
    return 0;
}

static void AppendSpacedAscii(WString& out, const char* word) {
    if (!out.empty() && out[out.size() - 1] != (cea_wch)' ') {
        out.push_back((cea_wch)' ');
    }
    out.append(wfrom_ascii(word));
    out.push_back((cea_wch)' ');
}

WString TextNormalizer::Normalize(const WString& input) const {
    WString substituted = dict_.Apply(input);
    if (punct_level_ == CEA_PUNCT_NONE) {
        return wtrim_copy(substituted);
    }
    WString out;
    out.reserve(substituted.size() + 16);
    for (size_t i = 0; i < substituted.size(); ++i) {
        cea_wch ch = substituted[i];
        const char* pname = PunctuationName(ch, punct_level_);
        if (pname != 0) {
            AppendSpacedAscii(out, pname);
        } else {
            out.push_back(ch);
        }
    }
    return wtrim_copy(out);
}

WString TextNormalizer::SpellChars(const WString& input) const {
    WString out;
    for (size_t i = 0; i < input.size(); ++i) {
        if (i > 0) {
            out.push_back((cea_wch)' ');
        }
        cea_wch ch = input[i];
        if (ch == ' ') {
            out.append(wfrom_ascii("space"));
        } else {
            const char* pname = PunctuationName(ch, CEA_PUNCT_ALL);
            if (pname != 0) {
                out.append(wfrom_ascii(pname));
            } else {
                out.push_back(ch);
            }
        }
    }
    return out;
}

WString TextNormalizer::SpellPhonetic(const WString& input) const {
    WString out;
    for (size_t i = 0; i < input.size(); ++i) {
        if (i > 0) {
            out.push_back((cea_wch)' ');
        }
        cea_wch ch = input[i];
        if (ch < 128U) {
            const char* word = PhoneticWordForAscii((char)ch);
            if (word != 0) {
                out.append(wfrom_ascii(word));
                continue;
            }
            const char* pname = PunctuationName(ch, CEA_PUNCT_ALL);
            if (pname != 0) {
                out.append(wfrom_ascii(pname));
                continue;
            }
        }
        out.push_back(ch);
    }
    return out;
}

SpeechQueue::SpeechQueue(CeaSpeechSink* sink, TextNormalizer* normalizer)
    : sink_(sink),
      normalizer_(normalizer),
      next_mark_id_(1U),
      is_speaking_(false),
      muted_(false),
      rate_(50),
      volume_(80),
      pitch_(50) {}

static cea_i32 Clamp0To100(cea_i32 v) {
    if (v < 0) return 0;
    if (v > 100) return 100;
    return v;
}

void SpeechQueue::RecordHistory(const WString& raw_text) {
    if (raw_text.empty()) {
        return;
    }
    history_.insert(history_.begin(), raw_text);
    if (history_.size() > CEA_SPEECH_HISTORY_CAPACITY) {
        history_.pop_back();
    }
}

cea_u32 SpeechQueue::Speak(const WString& text,
                           bool interrupt,
                           CeaSpeechPriority priority,
                           cea_u32 flags) {
    if (text.empty()) {
        return 0;
    }
    RecordHistory(text);
    if (muted_ || sink_ == 0) {
        return 0;
    }

    WString processed = text;
    if (normalizer_ != 0 && (flags & 0x0006U) == 0) {
        processed = normalizer_->Normalize(text);
    }
    if (processed.empty()) {
        return 0;
    }

    cea_u32 mark = next_mark_id_++;
    if (next_mark_id_ == 0) {
        next_mark_id_ = 1U;
    }

    CeaQueuedUtterance item;
    item.text = processed;
    item.priority = priority;
    item.flags = flags;
    item.mark_id = mark;

    if (interrupt) {
        pending_.clear();
        sink_->SendStop();
        is_speaking_ = sink_->SendSpeak(item.text, item.flags | 0x0001U, item.mark_id);
        return mark;
    }

    /* Insert by priority (higher priority before lower, FIFO within same) */
    size_t insert_pos = pending_.size();
    for (size_t i = 0; i < pending_.size(); ++i) {
        if ((int)priority > (int)pending_[i].priority) {
            insert_pos = i;
            break;
        }
    }
    pending_.insert(pending_.begin() + (ptrdiff_t)insert_pos, item);

    if (!is_speaking_) {
        FlushNext();
    }
    return mark;
}

void SpeechQueue::Stop() {
    pending_.clear();
    is_speaking_ = false;
    if (sink_ != 0) {
        sink_->SendStop();
    }
}

void SpeechQueue::FlushNext() {
    if (sink_ == 0 || muted_ || pending_.empty()) {
        is_speaking_ = false;
        return;
    }
    CeaQueuedUtterance next = pending_[0];
    pending_.erase(pending_.begin());
    is_speaking_ = sink_->SendSpeak(next.text, next.flags, next.mark_id);
}

void SpeechQueue::OnUtteranceFinished(cea_u32 mark_id) {
    CEA_UNUSED(mark_id);
    is_speaking_ = false;
    FlushNext();
}

cea_u32 SpeechQueue::RepeatLast() {
    if (history_.empty()) {
        return 0;
    }
    WString last = history_[0];
    return Speak(last, true, CEA_PRIO_HIGH, 0);
}

cea_u32 SpeechQueue::SpellLast() {
    if (history_.empty()) {
        return 0;
    }
    WString last = history_[0];
    if (normalizer_ != 0) {
        last = normalizer_->SpellChars(last);
    }
    return Speak(last, true, CEA_PRIO_HIGH, 0x0002U);
}

cea_u32 SpeechQueue::SpellLastPhonetic() {
    if (history_.empty()) {
        return 0;
    }
    WString last = history_[0];
    if (normalizer_ != 0) {
        last = normalizer_->SpellPhonetic(last);
    }
    return Speak(last, true, CEA_PRIO_HIGH, 0x0004U);
}

WString SpeechQueue::GetLastSpoken() const {
    return history_.empty() ? WString() : history_[0];
}

WString SpeechQueue::GetHistoryItem(size_t index_from_latest) const {
    if (index_from_latest >= history_.size()) {
        return WString();
    }
    return history_[index_from_latest];
}

size_t SpeechQueue::GetHistoryCount() const {
    return history_.size();
}

size_t SpeechQueue::GetPendingCount() const {
    return pending_.size();
}

void SpeechQueue::SetMute(bool mute) {
    muted_ = mute;
    if (muted_) {
        Stop();
    }
}

bool SpeechQueue::IsMuted() const {
    return muted_;
}

void SpeechQueue::SetRate(cea_i32 rate) {
    rate_ = Clamp0To100(rate);
    if (sink_ != 0) {
        sink_->SendSetRate(rate_);
    }
}

cea_i32 SpeechQueue::GetRate() const {
    return rate_;
}

void SpeechQueue::AdjustRate(cea_i32 delta) {
    SetRate(rate_ + delta);
}

void SpeechQueue::SetVolume(cea_i32 vol) {
    volume_ = Clamp0To100(vol);
    if (sink_ != 0) {
        sink_->SendSetVolume(volume_);
    }
}

cea_i32 SpeechQueue::GetVolume() const {
    return volume_;
}

void SpeechQueue::AdjustVolume(cea_i32 delta) {
    SetVolume(volume_ + delta);
}

void SpeechQueue::SetPitch(cea_i32 pitch) {
    pitch_ = Clamp0To100(pitch);
    if (sink_ != 0) {
        sink_->SendSetPitch(pitch_);
    }
}

cea_i32 SpeechQueue::GetPitch() const {
    return pitch_;
}

void SpeechQueue::AdjustPitch(cea_i32 delta) {
    SetPitch(pitch_ + delta);
}

} /* namespace cea */
