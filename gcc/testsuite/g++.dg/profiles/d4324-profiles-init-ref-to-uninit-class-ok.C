// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "cstddef")]];
[[profiles::exempt(std::init, angle_header: "memory")]];
[[profiles::exempt(std::init, angle_header: "span")]];

#include <cstddef>
#include <memory>
#include <span>

std::span<int> make_slots [[ref_to_uninit]] (std::size_t n);
void take_uninit_span (std::span<int> s [[ref_to_uninit]]);
void fill_span [[now_init]] (std::span<int> s [[ref_to_uninit]]);

std::span<int>
passthrough [[ref_to_uninit]] (std::span<int> s [[ref_to_uninit]])
{
  return s;
}

void
use_span_ok ()
{
  std::span<int> sp [[ref_to_uninit]] = make_slots (4);
  std::span<int> sub [[ref_to_uninit]] = sp.subspan (1);
  int *p [[ref_to_uninit]] = sp.data ();
  std::construct_at (p, 1);
  sp[0] = 42;
  take_uninit_span (sp);
  take_uninit_span (sub);
  fill_span (sp);

  int buf [[uninit]] [4];
  std::span<int> local_sp [[ref_to_uninit]] (buf, 4);
  take_uninit_span (local_sp);
}

struct Holder
{
  std::span<int> sp [[ref_to_uninit]];
};

void
use_holder_ok (Holder &h)
{
  take_uninit_span (h.sp);
}
