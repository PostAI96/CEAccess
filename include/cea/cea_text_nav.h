#ifndef CEA_TEXT_NAV_H
#define CEA_TEXT_NAV_H

/*
 * Portable UTF-16 text navigator for character, word, sentence, line,
 * and paragraph movement and extraction.
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"

#ifdef __cplusplus

namespace cea {

class TextNavigator {
public:
    TextNavigator();

    void SetText(const WString& text);
    const WString& GetText() const;

    void SetCaret(size_t pos);
    size_t GetCaret() const;

    size_t MoveNextChar();
    size_t MovePrevChar();
    size_t MoveNextWord();
    size_t MovePrevWord();
    size_t MoveNextSentence();
    size_t MovePrevSentence();
    size_t MoveLineStart();
    size_t MoveLineEnd();
    size_t MoveNextLine();
    size_t MovePrevLine();
    size_t MoveNextParagraph();
    size_t MovePrevParagraph();

    WString GetCurrentChar() const;
    WString GetCurrentWord() const;
    WString GetCurrentSentence() const;
    WString GetCurrentLine() const;
    WString GetCurrentParagraph() const;
    WString GetFromCaret() const;

private:
    static bool IsSpace(cea_wch ch);
    static bool IsWordChar(cea_wch ch);
    static bool IsSentenceEnd(cea_wch ch);

    WString text_;
    size_t caret_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_TEXT_NAV_H */
