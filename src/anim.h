#ifndef VISTA_ANIM_H
#define VISTA_ANIM_H

#include <algorithm>
#include <chrono>
#include <cmath>

namespace vista
{

typedef std::chrono::steady_clock Clock;

inline float
easeOutCubic (float t)
{
  float u = 1 - t;
  return 1 - u * u * u;
}

/* A value easing towards a target over time; retargeting starts from
 * wherever it had got to. */
class Fade
{
  public:
    Fade () {}
    explicit Fade (float value) : from (value), to (value) {}

    float progress (Clock::time_point now) const
    {
      if (!running)
        return 1;
      float elapsed = std::chrono::duration<float> (now - start).count ();
      return std::min (elapsed / std::max (duration, 1e-6f), 1.0f);
    }

    float current (Clock::time_point now) const
    {
      return from + (to - from) * easeOutCubic (progress (now));
    }

    bool done (Clock::time_point now) const { return progress (now) >= 1; }

    float target () const { return to; }

    float length () const { return duration; }

    /* Eases to `target` over `full` seconds scaled by the distance left, or
     * jumps there if `animate` is false. */
    void retarget (float target, bool animate, float full, Clock::time_point now)
    {
      float value = current (now);
      if (animate && value != target)
      {
        from = value;
        to = target;
        start = now;
        duration = full * std::fabs (target - value);
        running = true;
      }
      else
      {
        *this = Fade (target);
      }
    }

    /* Restarts from 0 to 1 over `seconds`. */
    void restart (float seconds, Clock::time_point now)
    {
      from = 0;
      to = 1;
      start = now;
      duration = seconds;
      running = seconds > 0;
      if (!running)
        from = 1;
    }

  private:
    float from = 0, to = 0;
    Clock::time_point start;
    float duration = 0;
    bool running = false;
};

/* Panels, docks and dialogs fade linearly over the whole transition,
 * starting from their displayed opacity when the animation reverses. */
inline float
detailAlpha (float from, const Fade &openness, Clock::time_point now)
{
  float target = 1 - openness.target ();
  return from + (target - from) * openness.progress (now);
}

}

#endif
