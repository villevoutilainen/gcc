// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];
[[profiles::exempt(std::invalidation, angle_header: "unordered_map")]];

#include <unordered_map>
#include <vector>

int
bad_vector_push_back ()
{
  std::vector<int> v = { 1, 2, 3 };
  int *p = &v[0];
  v.push_back (4);
  return *p; // { dg-error "invalidated" }
}

int
bad_unordered_map_subscript ()
{
  std::unordered_map<int, int> um = { { 1, 10 } };
  auto it = um.find (1);
  um[2] = 20; // operator[] may rehash and invalidate iterators!
  return it->second; // { dg-error "invalidated" }
}
