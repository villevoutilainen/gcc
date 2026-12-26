// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
[[profiles::exempt(std::init, angle_header: "span")]];

#include <memory>
#include <span>

void
bad_uninitialized_on_initialized ()
{
  int init[4] = { 1, 2, 3, 4 };
  int src[4] = { 5, 6, 7, 8 };
  std::uninitialized_fill (init, init + 4, 7); // { dg-error "must refer to" }
  std::uninitialized_fill_n (init, 4, 8); // { dg-error "must refer to" }
  std::uninitialized_copy (src, src + 4, init); // { dg-error "must refer to" }
  std::uninitialized_default_construct (init, init + 4); // { dg-error "must refer to" }
  std::uninitialized_value_construct (init, init + 4); // { dg-error "must refer to" }

  std::span<int> plain_sp (init, 4);
  std::ranges::uninitialized_fill (plain_sp, 9); // { dg-error "must refer to" }
}
