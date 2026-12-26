// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <memory>

struct X
{
  int m;
  ~X ();
};

void
ok_param_cycle (X *p [[ref_to_uninit]])
{
  std::construct_at (p, X{ 1 });
  std::destroy_at (p);
  std::construct_at (p, X{ 2 });
  std::destroy_at (p);
}

void
ok_ranges_cycle (X *p [[ref_to_uninit]])
{
  std::ranges::construct_at (p, X{ 1 });
  std::ranges::destroy_at (p);
  std::ranges::construct_at (p, X{ 2 });
  std::ranges::destroy_at (p);
}

void
ok_explicit_dtor (X *p [[ref_to_uninit]])
{
  std::construct_at (p, X{ 1 });
  p->~X ();
  std::construct_at (p, X{ 2 });
}

void
ok_uninit_local_nontriv ()
{
  X x [[uninit]];
  std::construct_at (&x, X{ 1 });
}

void
ok_local_destroy_reconstruct ()
{
  X x{ 1 };
  std::destroy_at (&x);
  std::construct_at (&x, X{ 2 });
}

void
ok_branch_both_init (bool b)
{
  X x [[uninit]];
  if (b)
    std::construct_at (&x, X{ 1 });
  else
    std::construct_at (&x, X{ 2 });
}

void
ok_multi_local_destroy_reconstruct ()
{
  int other = 0;
  int arr[4] = { 1, 2, 3, 4 };
  X x [[uninit]];
  std::construct_at (&x, X{ 1 });
  std::destroy_at (&x);
  std::construct_at (&x, X{ 2 });
  (void) other;
  (void) arr;
}
