// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];
[[profiles::exempt(std::invalidation, angle_header: "string")]];
[[profiles::exempt(std::invalidation, angle_header: "deque")]];
[[profiles::exempt(std::invalidation, angle_header: "list")]];
[[profiles::exempt(std::invalidation, angle_header: "array")]];
[[profiles::exempt(std::invalidation, angle_header: "map")]];
[[profiles::exempt(std::invalidation, angle_header: "unordered_map")]];

#include <array>
#include <deque>
#include <list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

int
ok_vector_accessors ()
{
  std::vector<int> v = { 1, 2, 3 };
  int *p = &v[0];
  v[1] = 42;
  v.at (2) = 99;
  v.front () = 7;
  v.back () = 8;
  auto it = v.begin ();
  int *d = v.data ();
  return *p + *it + *d;
}

int
ok_string_and_deque_and_list ()
{
  std::string s = "abc";
  char *cp = &s[0];
  s[1] = 'x';
  s.back () = 'z';

  std::deque<int> dq = { 10, 20 };
  int *dp = &dq.front ();
  dq[1] = 30;

  std::list<int> ls = { 1, 2 };
  int *lp = &ls.front ();
  ls.back () = 5;

  return *cp + *dp + *lp;
}

int
ok_array_and_maps ()
{
  std::array<int, 3> a = { 1, 2, 3 };
  int *ap = &a[0];
  a.fill (7);

  std::map<int, int> m = { { 1, 10 }, { 2, 20 } };
  int *mp = &m.at (1);
  auto mit = m.find (2);

  std::unordered_map<int, int> um = { { 1, 10 }, { 2, 20 } };
  int *ump = &um.at (1);
  auto umit = um.find (2);

  return *ap + *mp + mit->second + *ump + umit->second;
}
