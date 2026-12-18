// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

void
f ()
{
  auto u = std::make_unique<int> (7);
  int *p = u.get ();
  u.reset ();
  *p = 9; // { dg-error "potentially invalidated by an earlier mutation" }
}
