#include "search.h"

#include <algorithm>
#include <cstring>

#include <glib.h>

namespace vista
{

namespace
{

/* Case-folded and normalized, so differently written but equal text
 * compares the same. */
std::string
folded (const std::string &text)
{
  gchar *fold = g_utf8_casefold (text.c_str (), text.size ());
  gchar *norm = g_utf8_normalize (fold, -1, G_NORMALIZE_ALL);
  std::string result (norm ? norm : "");
  g_free (norm);
  g_free (fold);
  return result;
}

std::string
trimmed (const std::string &text)
{
  const char *spaces = " \t\n\r\f\v";
  size_t start = text.find_first_not_of (spaces);
  if (start == std::string::npos)
    return std::string ();
  return text.substr (start, text.find_last_not_of (spaces) + 1 - start);
}

bool
isSpace (char32_t c)
{
  return g_unichar_isspace (c);
}

std::u32string
toChars (const std::string &text)
{
  glong n = 0;
  gunichar *chars = g_utf8_to_ucs4_fast (text.c_str (), text.size (), &n);
  std::u32string result (chars, chars + n);
  g_free (chars);
  return result;
}

}

std::string
filterQuery (const std::string &text)
{
  return folded (trimmed (text));
}

void
WindowNames::setTitle (const std::string &text)
{
  original = text;
  foldedTitle = folded (text);
}

void
WindowNames::addApplication (const std::string &name)
{
  applications.push_back (folded (name));
}

bool
WindowNames::matches (const std::string &query) const
{
  if (query.empty () || foldedTitle.find (query) != std::string::npos)
    return true;
  return std::any_of (applications.begin (), applications.end (), [&query] (const std::string &name) {
    return name.find (query) != std::string::npos;
  });
}

std::string
Field::utf8 () const
{
  gchar *text = g_ucs4_to_utf8 (reinterpret_cast<const gunichar *> (chars.data ()),
                                chars.size (), NULL, NULL, NULL);
  std::string result (text ? text : "");
  g_free (text);
  return result;
}

std::pair<size_t, size_t>
Field::selection () const
{
  return { std::min (caretPos, anchor), std::max (caretPos, anchor) };
}

void
Field::clear ()
{
  *this = Field ();
}

void
Field::selectAll ()
{
  anchor = 0;
  caretPos = chars.size ();
}

void
Field::insert (const std::string &text)
{
  /* Only text that's valid and has no line breaks or other controls. */
  if (!g_utf8_validate (text.c_str (), text.size (), NULL))
    return;
  std::u32string add = toChars (text);
  add.erase (std::remove_if (add.begin (), add.end (),
                             [] (char32_t c) { return g_unichar_iscntrl (c); }),
             add.end ());
  auto [start, end] = selection ();
  chars.replace (start, end - start, add);
  caretPos = anchor = start + add.size ();
}

void
Field::deleteTowards (Motion motion)
{
  if (caretPos == anchor)
    anchor = target (motion);
  insert ("");
}

void
Field::backspace (bool word)
{
  deleteTowards (word ? Motion::WordLeft : Motion::Left);
}

void
Field::del (bool word)
{
  deleteTowards (word ? Motion::WordRight : Motion::Right);
}

void
Field::setCaret (size_t pos, bool extend)
{
  caretPos = std::min (pos, chars.size ());
  if (!extend)
    anchor = caretPos;
}

void
Field::selectWordAt (size_t pos)
{
  if (chars.empty ())
    return;
  /* The character at `pos`, or the last one when past the end. */
  size_t at = std::min (pos, chars.size () - 1);
  bool space = isSpace (chars[at]);
  size_t start = at, end = at + 1;
  while (start > 0 && isSpace (chars[start - 1]) == space)
    start--;
  while (end < chars.size () && isSpace (chars[end]) == space)
    end++;
  anchor = start;
  caretPos = end;
}

void
Field::moveCaret (Motion motion, bool extend)
{
  auto [start, end] = selection ();
  if (motion == Motion::Left && !extend && start != end)
    caretPos = start;
  else if (motion == Motion::Right && !extend && start != end)
    caretPos = end;
  else
    caretPos = target (motion);
  if (!extend)
    anchor = caretPos;
}

size_t
Field::target (Motion motion) const
{
  size_t i = caretPos, n = chars.size ();
  switch (motion)
  {
    case Motion::Home:
      return 0;
    case Motion::End:
      return n;
    case Motion::Left:
      return i > 0 ? i - 1 : 0;
    case Motion::Right:
      return std::min (i + 1, n);
    /* To the start of this word, or the previous one. */
    case Motion::WordLeft:
      while (i > 0 && isSpace (chars[i - 1]))
        i--;
      while (i > 0 && !isSpace (chars[i - 1]))
        i--;
      return i;
    /* To the end of this word, or the next one, as GTK does. */
    case Motion::WordRight:
      while (i < n && isSpace (chars[i]))
        i++;
      while (i < n && !isSpace (chars[i]))
        i++;
      return i;
  }
  return i;
}

size_t
Field::byteOffset (size_t pos) const
{
  size_t bytes = 0;
  for (size_t i = 0; i < std::min (pos, chars.size ()); i++)
    bytes += g_unichar_to_utf8 (chars[i], NULL);
  return bytes;
}

size_t
Field::charOffset (size_t byte) const
{
  size_t bytes = 0;
  for (size_t i = 0; i < chars.size (); i++)
  {
    if (bytes >= byte)
      return i;
    bytes += g_unichar_to_utf8 (chars[i], NULL);
  }
  return chars.size ();
}

}
