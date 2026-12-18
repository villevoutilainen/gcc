// { dg-do compile { target c++11 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "functional")]];

#include <functional>

std::function<int ()>
f ()
{
  int x = 7;
  return [&] { return x; }; // { dg-error "returning a pointer or container that may hold a pointer to a local" }
}
