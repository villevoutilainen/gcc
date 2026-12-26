// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
[[profiles::exempt(std::init, angle_header: "new")]];

#include <memory>
#include <new>

void
bad_plain_from_allocator_and_new ()
{
  std::allocator<int> a;
  int *p1 = a.allocate (1); // { dg-error "not marked" }
  int *p2 = std::allocator_traits<std::allocator<int>>::allocate (a, 1); // { dg-error "not marked" }
  void *raw1 = ::operator new (sizeof (int)); // { dg-error "not marked" }
  void *raw2 = ::operator new[] (16); // { dg-error "not marked" }
  (void) p1; (void) p2; (void) raw1; (void) raw2;
}
