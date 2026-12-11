#ifndef VISTA_TYPING_H
#define VISTA_TYPING_H

#include <cstdint>
#include <string>

struct xkb_context;
struct xkb_compose_table;
struct xkb_compose_state;

namespace vista
{

/* Turns typed keys (as keysyms, with Shift and the layout applied) into
 * text, putting together accented letters from dead keys and Compose
 * sequences as the locale's compose table (or ~/.XCompose) says. */
class Typing
{
  public:
    struct Result
    {
      /* Whether the key was for typing: it typed `text`, or is part of a
       * compose sequence (and `text` is empty). */
      bool typed = false;
      std::string text;
    };

    /* For `locale`, or the one in the environment if null. */
    explicit Typing (const char *locale = NULL);
    ~Typing ();
    Typing (const Typing &) = delete;
    Typing &operator= (const Typing &) = delete;

    Result feed (uint32_t keysym);
    /* Drops a compose sequence that's been started. */
    void reset ();

  private:
    xkb_context *context = NULL;
    xkb_compose_table *table = NULL;
    xkb_compose_state *state = NULL;
};

}

#endif
