#ifndef VISTA_SEARCH_H
#define VISTA_SEARCH_H

#include <string>
#include <utility>
#include <vector>

namespace vista
{

/* Trim and fold once per edit, then compare against cached UTF-8 names. */
std::string filterQuery (const std::string &text);

class WindowNames
{
  public:
    void setTitle (const std::string &text);
    const std::string &title () const { return original; }
    void addApplication (const std::string &name);
    bool matches (const std::string &query) const;

  private:
    std::string original, foldedTitle;
    std::vector<std::string> applications;
};

/* Single-line text with a caret and selection, counted in characters
 * (Unicode code points). The selection runs from the anchor to the
 * caret. */
class Field
{
  public:
    enum class Motion
    {
      Left,
      Right,
      WordLeft,
      WordRight,
      Home,
      End,
    };

    const std::u32string &text () const { return chars; }
    std::string utf8 () const;
    bool empty () const { return chars.empty (); }
    size_t caret () const { return caretPos; }
    /* Start and end of the selection; equal when nothing is selected. */
    std::pair<size_t, size_t> selection () const;

    void clear ();
    void selectAll ();
    /* Replaces the selection with `text`, UTF-8. */
    void insert (const std::string &text);
    /* Deletes the selection, or back to the previous character or word. */
    void backspace (bool word);
    /* Deletes the selection, or up to the next character or end of word. */
    void del (bool word);
    /* Puts the caret at `pos`, extending the selection if `extend`. */
    void setCaret (size_t pos, bool extend);
    /* Selects the word at `pos`, or the run of spaces if it's between
     * words, as double-clicking does. */
    void selectWordAt (size_t pos);
    /* Moves the caret, extending the selection if `extend`. Without it,
     * Left and Right collapse a selection to its start or end. */
    void moveCaret (Motion, bool extend);

    /* The byte offset in utf8 () of character `pos`, and back. */
    size_t byteOffset (size_t pos) const;
    size_t charOffset (size_t byte) const;

  private:
    size_t target (Motion) const;
    void deleteTowards (Motion);

    std::u32string chars;
    size_t caretPos = 0;
    size_t anchor = 0;
};

}

#endif
