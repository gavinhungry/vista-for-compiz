#include "typing.h"

#include <cstdlib>

#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>

namespace vista
{

namespace
{

const char *
environmentLocale ()
{
  for (const char *name : { "LC_ALL", "LC_CTYPE", "LANG" })
  {
    const char *value = std::getenv (name);
    if (value && *value)
      return value;
  }
  return "C";
}

std::string
keysymText (uint32_t keysym)
{
  char buf[16];
  int n = xkb_keysym_to_utf8 (keysym, buf, sizeof buf);
  /* n counts the terminating NUL; control keys type nothing. */
  if (n <= 1 || (unsigned char) buf[0] < 0x20 || buf[0] == 0x7f)
    return std::string ();
  return std::string (buf, n - 1);
}

}

Typing::Typing (const char *locale)
{
  context = xkb_context_new (XKB_CONTEXT_NO_FLAGS);
  if (context)
    table = xkb_compose_table_new_from_locale (context, locale ? locale : environmentLocale (),
                                               XKB_COMPOSE_COMPILE_NO_FLAGS);
  if (table)
    state = xkb_compose_state_new (table, XKB_COMPOSE_STATE_NO_FLAGS);
}

Typing::~Typing ()
{
  xkb_compose_state_unref (state);
  xkb_compose_table_unref (table);
  xkb_context_unref (context);
}

Typing::Result
Typing::feed (uint32_t keysym)
{
  Result result;
  if (!state || xkb_compose_state_feed (state, keysym) == XKB_COMPOSE_FEED_IGNORED)
  {
    result.text = keysymText (keysym);
    result.typed = !result.text.empty ();
    return result;
  }

  switch (xkb_compose_state_get_status (state))
  {
    case XKB_COMPOSE_COMPOSING:
      result.typed = true;
      break;
    case XKB_COMPOSE_COMPOSED:
    {
      char buf[64];
      if (xkb_compose_state_get_utf8 (state, buf, sizeof buf) > 0)
        result.text = buf;
      else
        result.text = keysymText (xkb_compose_state_get_one_sym (state));
      result.typed = true;
      xkb_compose_state_reset (state);
      break;
    }
    /* A sequence that leads nowhere types nothing, as in GTK. */
    case XKB_COMPOSE_CANCELLED:
      result.typed = true;
      xkb_compose_state_reset (state);
      break;
    case XKB_COMPOSE_NOTHING:
      result.text = keysymText (keysym);
      result.typed = !result.text.empty ();
      break;
  }
  return result;
}

void
Typing::reset ()
{
  if (state)
    xkb_compose_state_reset (state);
}

}
