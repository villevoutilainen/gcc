// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];
[[profiles::exempt(std::invalidation, angle_header: "utility")]];

#include <memory>
#include <utility>

struct S
{
  int m;
  ~S ();
};

void
reconstruct ()
{
  S s{ 1 };
  S *p = &s;
  std::destroy_at (p);
  std::construct_at (p, S{ 2 });
  p->m = 3;
}

void
ranges_reconstruct ()
{
  S s{ 1 };
  S *p = &s;
  std::ranges::destroy_at (p);
  std::ranges::construct_at (p, S{ 2 });
  p->m = 3;
}

void
rebind_param (S *p, S *other)
{
  std::destroy_at (p);
  p = other;
  p->m = 4;
}

void
distinct_local ()
{
  S x{ 1 }, y{ 2 };
  S *px = &x;
  std::destroy_at (&y);
  px->m = 3;
  std::construct_at (&y, S{ 4 });
}

void
now_valid_revives (S *p)
{
  std::destroy_at (p);
  std::now_valid (*p);
  p->m = 5;
}
