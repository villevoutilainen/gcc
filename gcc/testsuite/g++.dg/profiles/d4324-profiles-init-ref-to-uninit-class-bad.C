// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "cstddef")]];
[[profiles::exempt(std::init, angle_header: "span")]];

#include <cstddef>
#include <span>

std::span<int> make_slots [[ref_to_uninit]] (std::size_t n);
std::span<int> make_plain (std::size_t n);
void take_plain_span (std::span<int> s);
void take_uninit_span (std::span<int> s [[ref_to_uninit]]);

void
bad_assign_to_plain ()
{
  std::span<int> plain = make_slots (4); // { dg-error "not marked" }
  (void) plain;
}

void
bad_assign_plain_to_uninit ()
{
  std::span<int> sp [[ref_to_uninit]] = make_plain (4); // { dg-error "marked" }
  (void) sp;
}

void
bad_member_propagation ()
{
  std::span<int> sp [[ref_to_uninit]] = make_slots (4);
  int *plain_p = sp.data (); // { dg-error "not marked" }
  std::span<int> plain_sub = sp.subspan (1); // { dg-error "not marked" }
  int x = sp[0]; // { dg-error "reading through" }
  (void) plain_p;
  (void) plain_sub;
  (void) x;
}

void
bad_call_mismatch ()
{
  std::span<int> sp [[ref_to_uninit]] = make_slots (4);
  std::span<int> plain = make_plain (4);
  take_plain_span (sp); // { dg-error "refers to" }
  take_uninit_span (plain); // { dg-error "must refer to" }
}

std::span<int>
bad_return (std::span<int> sp [[ref_to_uninit]])
{
  return sp; // { dg-error "not itself marked" }
}
