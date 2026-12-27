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
bad_double_destroy_same_elem (Pair *p, int n)
{
  for (int i = 0; i < n; ++i)
    {
      p->~Pair (); // { dg-error "when it may already be uninitialized" }
      // Forgot ++p!
    }
}

int
bad_read_before_advance (Pair *p, int n)
{
  int sum = 0;
  for (int i = 0; i < n; ++i)
    {
      std::destroy_at (p);
      sum += p->data; // { dg-error "read while uninitialized after destruction" }
      ++p;
    }
  return sum;
}

void
bad_destroy_uninit_after_advance (Pair *p [[ref_to_uninit]], int n)
{
  for (int i = 0; i < n; ++i)
    {
      std::construct_at (p);
      ++p;
      // After ++p, p points to the next still-uninitialized element.
      std::destroy_at (p); // { dg-error "when it may already be uninitialized" }
    }
}
