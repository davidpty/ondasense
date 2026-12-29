#include "Signal.h"
#include <cassert>
int main() {
  Frame f{};
  Shape s;
  assert(!s.push(f));
  for (int i = 0; i < 64; i++)
    f.iq[2 * i] = 10;
  for (unsigned i = 0; i < Shape::budget; i++) {
    f.us += 10000;
    assert(s.push(f));
  }
  assert(s.learned == Shape::budget && s.distance == 0);
  for (int i = 0; i < 64; i++)
    f.iq[2 * i] *= 2;
  f.iq[64] = 127;
  f.us += 10000;
  s.push(f);
  assert(s.distance == 0 && s.change == 0);
  f.iq[30] = 70;
  f.us += 10000;
  s.push(f);
  assert(s.change > 0 && s.distance > 0 && s.trend > 0);
  f.us += 400000;
  s.push(f);
  assert(s.distance > 0 && s.change == 0 && s.trend == 0);
  s.reset();
  assert(!s.valid && s.learned == 0);
}
