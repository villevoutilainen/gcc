// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "span")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <span>
#include <vector>

void
blk_ptr ()
{
  int *p = nullptr;
  {
    int x = 1;
    p = &x; // { dg-error "storing a pointer or object" }
  }
  *p = 2;
}

void
blk_indirect ()
{
  int *p = nullptr;
  {
    int x = 1;
    int *q = &x;
    p = q; // { dg-error "storing a pointer or object" }
  }
}

void
blk_vec ()
{
  std::vector<int *> v;
  {
    int x = 1;
    v.push_back (&x); // { dg-error "storing a pointer or object" }
  }
}

void
blk_vec_idx ()
{
  std::vector<int *> v (1);
  {
    int x = 1;
    v[0] = &x; // { dg-error "storing a pointer or object" }
  }
}

void
blk_span ()
{
  std::span<const int> sp;
  {
    std::vector<int> v (3);
    sp = std::span<const int> (v); // { dg-error "storing a pointer or object" }
  }
}

void
blk_loop ()
{
  int *p = nullptr;
  for (int i = 0; i < 3; ++i)
    {
      int x = i;
      p = &x; // { dg-error "storing a pointer or object" }
    }
}
