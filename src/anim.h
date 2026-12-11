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

    /* Seconds since the current easing started. */
    float elapsed (Clock::time_point now) const
    {
      return running ? std::chrono::duration<float> (now - start).count () : duration;
    }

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

/* Opacity of everything that isn't in the overview (panels, docks, dialogs),
 * independent from eased movement: fade out immediately on opening, and
 * back in only during the final 150 ms of closing. Reverses from the
 * displayed alpha `from`. */
inline float
detailAlpha (float from, bool opening, float elapsed, float duration)
{
  if (opening)
  {
    float fade = std::min (0.070f * from, duration);
    if (fade <= 0)
      return 0;
    return from * (1 - std::clamp (elapsed / fade, 0.0f, 1.0f));
  }
  float fade = std::min (0.150f * (1 - from), duration);
  if (fade <= 0)
    return 1;
  float t = std::clamp ((elapsed - (duration - fade)) / fade, 0.0f, 1.0f);
  return from + (1 - from) * t;
}

}

#endif
