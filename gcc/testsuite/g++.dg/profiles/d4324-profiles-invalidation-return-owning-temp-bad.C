// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "span")]];
[[profiles::exempt(std::invalidation, angle_header: "string")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <span>
#include <string>
#include <vector>

struct MyView
{
  const char *p;
  MyView (const std::string &);
};

std::span<const int>
span_from_const_local ()
{
  const std::vector<int> v (3);
  return std::span<const int> (v); // { dg-error "may hold a pointer to a local" }
}

std::span<const int>
span_from_temp ()
{
  return std::span<const int> (std::vector<int> (3)); // { dg-error "may hold a pointer to a local" }
}

MyView
view_from_local ()
{
  std::string s ("hi");
  return MyView (s); // { dg-error "may hold a pointer to a local" }
}

MyView
view_from_temp ()
{
  return MyView (std::string ("hi")); // { dg-error "may hold a pointer to a local" }
}
