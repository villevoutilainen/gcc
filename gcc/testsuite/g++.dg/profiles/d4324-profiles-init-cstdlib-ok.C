// { dg-do compile { target c++17 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "cstdlib")]];

#include <cstdlib>

void
ok_cstdlib_alloc ()
{
  void *p1 [[ref_to_uninit]] = std::malloc (16);
  std::free (p1);

  void *p2 [[ref_to_uninit]] = std::aligned_alloc (16, 32);
  std::free (p2);

  void *p3 = std::calloc (4, sizeof (int));
  void *p4 [[ref_to_uninit]] = std::realloc (p3, 64);
  std::free (p4);
}
