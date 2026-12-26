// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
[[profiles::exempt(std::init, angle_header: "span")]];

#include <memory>
#include <span>

void
ok_uninitialized_algos ()
{
  std::allocator<int> a;
  int *p1 [[ref_to_uninit]] = a.allocate (4);
  std::uninitialized_fill (p1, p1 + 4, 7);
  std::uninitialized_fill_n (p1, 4, 8);
  std::uninitialized_value_construct (p1, p1 + 4);
  std::uninitialized_value_construct_n (p1, 4);
  std::uninitialized_default_construct (p1, p1 + 4);
  std::uninitialized_default_construct_n (p1, 4);

  int src[4] = { 1, 2, 3, 4 };
  std::uninitialized_copy (src, src + 4, p1);
  std::uninitialized_copy_n (src, 4, p1);
  std::uninitialized_move (src, src + 4, p1);
  std::uninitialized_move_n (src, 4, p1);
  a.deallocate (p1, 4);

  int buf [[uninit]] [4];
  std::uninitialized_fill (buf, buf + 4, 42);
  int read_ok = buf[0];
  (void) read_ok;

  int *p2 [[ref_to_uninit]] = a.allocate (4);
  std::span<int> sp [[ref_to_uninit]] (p2, 4);
  std::ranges::uninitialized_fill (sp, 9);
  std::ranges::uninitialized_value_construct (sp);
  std::ranges::uninitialized_copy (src, sp);
  a.deallocate (p2, 4);
}
