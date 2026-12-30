#include "cea/cea_text_nav.h"

namespace cea {

TextNavigator::TextNavigator() : caret_(0) {}

void TextNavigator::SetText(const WString& text) {
    text_ = text;
    caret_ = 0;
}

const WString& TextNavigator::GetText() const {
    return text_;
}

void TextNavigator::SetCaret(size_t pos) {
    caret_ = (pos > text_.size()) ? text_.size() : pos;
}

size_t TextNavigator::GetCaret() const {
    return caret_;
}

bool TextNavigator::IsSpace(cea_wch ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool TextNavigator::IsWordChar(cea_wch ch) {
    return (ch >= 'a' && ch <= 'z') ||
           (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') ||
           ch == '_' || ch >= 0x00C0U;
}

bool TextNavigator::IsSentenceEnd(cea_wch ch) {
    return ch == '.' || ch == '!' || ch == '?';
}

size_t TextNavigator::MoveNextChar() {
    if (caret_ < text_.size()) {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MovePrevChar() {
    if (caret_ > 0) {
        --caret_;
    }
    return caret_;
}

size_t TextNavigator::MoveNextWord() {
    size_t n = text_.size();
    while (caret_ < n && IsWordChar(text_[caret_])) {
        ++caret_;
    }
    while (caret_ < n && !IsWordChar(text_[caret_])) {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MovePrevWord() {
    while (caret_ > 0 && !IsWordChar(text_[caret_ - 1])) {
        --caret_;
    }
    while (caret_ > 0 && IsWordChar(text_[caret_ - 1])) {
        --caret_;
    }
    return caret_;
}

size_t TextNavigator::MoveNextSentence() {
    size_t n = text_.size();
    while (caret_ < n && !IsSentenceEnd(text_[caret_])) {
        ++caret_;
    }
    while (caret_ < n && IsSentenceEnd(text_[caret_])) {
        ++caret_;
    }
    while (caret_ < n && IsSpace(text_[caret_])) {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MovePrevSentence() {
    while (caret_ > 0 && IsSpace(text_[caret_ - 1])) {
        --caret_;
    }
    while (caret_ > 0 && IsSentenceEnd(text_[caret_ - 1])) {
        --caret_;
    }
    while (caret_ > 0 && !IsSentenceEnd(text_[caret_ - 1])) {
        --caret_;
    }
    while (caret_ < text_.size() && IsSpace(text_[caret_])) {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MoveLineStart() {
    while (caret_ > 0 && text_[caret_ - 1] != '\n') {
        --caret_;
    }
    return caret_;
}

size_t TextNavigator::MoveLineEnd() {
    size_t n = text_.size();
    while (caret_ < n && text_[caret_] != '\n' && text_[caret_] != '\r') {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MoveNextLine() {
    size_t n = text_.size();
    while (caret_ < n && text_[caret_] != '\n') {
        ++caret_;
    }
    if (caret_ < n && text_[caret_] == '\n') {
        ++caret_;
    }
    return caret_;
}

size_t TextNavigator::MovePrevLine() {
    MoveLineStart();
    if (caret_ > 0) {
        --caret_;
        MoveLineStart();
    }
    return caret_;
}

size_t TextNavigator::MoveNextParagraph() {
    size_t n = text_.size();
    while (caret_ < n) {
        if (text_[caret_] == '\n') {
            ++caret_;
            if (caret_ < n && (text_[caret_] == '\n' || text_[caret_] == '\r')) {
                while (caret_ < n && (text_[caret_] == '\n' || text_[caret_] == '\r')) {
                    ++caret_;
                }
                break;
            }
        } else {
            ++caret_;
        }
    }
    return caret_;
}

size_t TextNavigator::MovePrevParagraph() {
    while (caret_ > 0 && (text_[caret_ - 1] == '\n' || text_[caret_ - 1] == '\r')) {
        --caret_;
    }
    while (caret_ > 0) {
        if (text_[caret_ - 1] == '\n') {
            if (caret_ >= 2 && (text_[caret_ - 2] == '\n' || text_[caret_ - 2] == '\r')) {
                break;
            }
        }
        --caret_;
    }
    return caret_;
}

WString TextNavigator::GetCurrentChar() const {
    if (caret_ >= text_.size()) {
        return WString();
    }
    return text_.substr(caret_, 1);
}

WString TextNavigator::GetCurrentWord() const {
    if (text_.empty() || caret_ >= text_.size()) {
        return WString();
    }
    size_t s = caret_;
    if (!IsWordChar(text_[s])) {
        return text_.substr(s, 1);
    }
    while (s > 0 && IsWordChar(text_[s - 1])) {
        --s;
    }
    size_t e = s;
    while (e < text_.size() && IsWordChar(text_[e])) {
        ++e;
    }
    return text_.substr(s, e - s);
}

WString TextNavigator::GetCurrentSentence() const {
    if (text_.empty()) {
        return WString();
    }
    size_t s = caret_;
    if (s >= text_.size()) s = text_.size() - 1;
    while (s > 0 && !IsSentenceEnd(text_[s - 1])) {
        --s;
    }
    while (s < text_.size() && IsSpace(text_[s])) {
        ++s;
    }
    size_t e = s;
    while (e < text_.size() && !IsSentenceEnd(text_[e])) {
        ++e;
    }
    if (e < text_.size() && IsSentenceEnd(text_[e])) {
        ++e;
    }
    return text_.substr(s, e - s);
}

WString TextNavigator::GetCurrentLine() const {
    size_t s = caret_;
    while (s > 0 && text_[s - 1] != '\n') {
        --s;
    }
    size_t e = s;
    while (e < text_.size() && text_[e] != '\n' && text_[e] != '\r') {
        ++e;
    }
    return text_.substr(s, e - s);
}

WString TextNavigator::GetCurrentParagraph() const {
    if (text_.empty()) {
        return WString();
    }
    size_t s = caret_;
    while (s > 0) {
        if (text_[s - 1] == '\n' && s >= 2 && (text_[s - 2] == '\n' || text_[s - 2] == '\r')) {
            break;
        }
        --s;
    }
    size_t e = s;
    while (e < text_.size()) {
        if (text_[e] == '\n' && e + 1 < text_.size() && (text_[e + 1] == '\n' || text_[e + 1] == '\r')) {
            break;
        }
        ++e;
    }
    return wtrim_copy(text_.substr(s, e - s));
}

WString TextNavigator::GetFromCaret() const {
    if (caret_ >= text_.size()) {
        return WString();
    }
    return text_.substr(caret_);
}

} /* namespace cea */
