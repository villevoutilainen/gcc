// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "string")]];

#include <string>

void
f_data ()
{
  std::string s = "ab";
  char *p = s.data ();
  s.append ("cdefghijklmnop");
  *p = 'z'; // { dg-error "potentially invalidated by an earlier mutation" }
}

char
f_cstr ()
{
  std::string s = "ab";
  const char *p = s.c_str ();
  s.append ("cdefghijklmnop");
  return *p; // { dg-error "potentially invalidated by an earlier mutation" }
}
