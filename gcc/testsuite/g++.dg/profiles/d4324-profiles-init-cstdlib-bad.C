// { dg-do compile { target c++17 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "cstdlib")]];

#include <cstdlib>

void
bad_cstdlib_alloc ()
{
  void *p1 = std::malloc (16); // { dg-error "not marked" }
  void *p2 = std::aligned_alloc (16, 32); // { dg-error "not marked" }
  void *p3 = std::calloc (4, sizeof (int));
  void *p4 = std::realloc (p3, 64); // { dg-error "not marked" }
  void *p5 [[ref_to_uninit]] = std::calloc (4, sizeof (int)); // { dg-error "not marked" }
  (void) p1; (void) p2; (void) p4; (void) p5;
}
