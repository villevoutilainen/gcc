// { dg-do compile { target c++11 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "string")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <string>
#include <vector>

void
f_string ()
{
  std::string s = "ab";
  const char *p = s.c_str ();
  s.append ("cdefghijklmnop");
  (void) *p;
}

void
f_vector ()
{
  std::vector<int> v {1, 2};
  int *p = v.data ();
  v.push_back (9);
  (void) *p;
}
