// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <memory>

struct Pair
{
  int data = 0;
  ~Pair ();
};

void
ok_destroy_loop_explicit_dtor (Pair *p, int n)
{
  for (int i = 0; i < n; ++i)
    {
      if (p->data)
	p->~Pair ();
      ++p;
    }
}

void
ok_destroy_loop_destroy_at (Pair *first, Pair *last)
{
  for (; first != last; ++first)
    std::destroy_at (first);
}

void
ok_construct_loop_ref_to_uninit (Pair *p [[ref_to_uninit]], int n)
{
  for (int i = 0; i < n; ++i)
    {
      std::construct_at (p);
      ++p;
    }
}
