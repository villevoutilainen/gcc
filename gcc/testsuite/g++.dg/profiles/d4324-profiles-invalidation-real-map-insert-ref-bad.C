// { dg-do compile { target c++11 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "map")]];

#include <map>

void
f ()
{
  std::map<int, int> m {{1, 1}};
  int &r = m[1];
  m.insert ({2, 2});
  r = 7; // { dg-error "potentially invalidated by an earlier mutation" }
}
