// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <memory>

struct X { int y; };

int
f ()
{
  X x [[uninit]];
  X *p [[ref_to_uninit]] = &x;
  std::construct_at (p, 5);
  return x.y;
}
