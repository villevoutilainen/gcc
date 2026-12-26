// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "list")]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <list>
#include <memory>

struct S
{
  int m;
  ~S ();
};

void
at_local ()
{
  S s{ 1 };
  std::destroy_at (&s);
  int v = s.m; // { dg-error "after destruction" }
  (void) v;
}

void
at_ptr ()
{
  S s{ 1 };
  S *p = &s;
  std::destroy_at (p);
  p->m = 2; // { dg-error "after destruction" }
}

void
at_scalar ()
{
  int x = 1;
  int *p = &x;
  std::destroy_at (p);
  *p = 2; // { dg-error "after destruction" }
}

void
at_param (S *p)
{
  std::destroy_at (p);
  p->m = 2; // { dg-error "after destruction" }
}

void
range_arr ()
{
  S a[2]{ { 1 }, { 2 } };
  S *p = &a[0];
  std::destroy (a, a + 2);
  p->m = 3; // { dg-error "after destruction" }
}

void
n_arr ()
{
  S a[2]{ { 1 }, { 2 } };
  S *p = &a[0];
  std::destroy_n (a, 2);
  p->m = 3; // { dg-error "after destruction" }
}

void
ranges_at ()
{
  S s{ 1 };
  S *p = &s;
  std::ranges::destroy_at (p);
  p->m = 2; // { dg-error "after destruction" }
}

void
ranges_destroy ()
{
  S a[2]{ { 1 }, { 2 } };
  S *q = &a[0];
  std::ranges::destroy (a);
  q->m = 3; // { dg-error "after destruction" }
}

void
ranges_n ()
{
  S b[2]{ { 1 }, { 2 } };
  S *r = &b[0];
  std::ranges::destroy_n (b, 2);
  r->m = 4; // { dg-error "after destruction" }
}

void
list_destroy ()
{
  std::list<S> l;
  auto it = l.begin ();
  std::destroy (l.begin (), l.end ());
  it->m = 5; // { dg-error "potentially invalidated" }
}

void
list_ranges_destroy ()
{
  std::list<S> l;
  auto it = l.begin ();
  std::ranges::destroy (l);
  it->m = 5; // { dg-error "potentially invalidated" }
}

void
branch_destroy (bool c)
{
  S s{ 1 };
  S *p = &s;
  if (c)
    std::destroy_at (p);
  p->m = 2; // { dg-error "after destruction" }
}

void
double_destroy (S *p)
{
  std::destroy_at (p);
  std::destroy_at (p); // { dg-error "after destruction" }
}
