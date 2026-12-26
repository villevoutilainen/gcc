// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <memory>
#include <vector>

int glob = 5;
int *glob_ptr = nullptr;

struct Holder
{
  int *p = nullptr;
};

struct NonTrivHolder
{
  int *p = nullptr;
  ~NonTrivHolder ();
};

void
glob_safe (int *param)
{
  static int s = 1;
  glob_ptr = &glob;
  glob_ptr = &s;
  glob_ptr = param;
  glob_ptr = nullptr;
}

void
out_safe (int **out, int *param)
{
  *out = param;
  *out = &glob;
  *out = nullptr;
}

void
no_dangling_safe (int **out)
{
  int x = 1;
  glob_ptr = std::no_dangling (&x);
  *out = std::no_dangling (&x);
}

void
throw_safe (int *param)
{
  int x = 1;
  if (x == 0)
    throw &glob;
  if (x == 1)
    throw param;
  if (x == 2)
    throw 42;
  throw std::no_dangling (&x);
}

void
byval_triv (Holder h)
{
  int x = 1;
  h.p = &x;
}

void
byval_nontriv (NonTrivHolder h)
{
  int x = 1;
  h.p = &x;
}

void
local_alias ()
{
  int x = 1;
  int *p = nullptr;
  int **pp = &p;
  *pp = &x;
}

void
scalar_out (int *out)
{
  int x = 1;
  *out = x;
}

void
push_safe (std::vector<int *> &v, int *p)
{
  v.push_back (p);
  v.push_back (&glob);
}

void
push_nested_ok (std::vector<std::vector<int>> &v)
{
  std::vector<int> a{ 1, 2 };
  v.push_back (std::no_escape (a));
  v.push_back (std::no_escape (std::vector<int>{ 3, 4 }));
}

void
same_block_ok ()
{
  int x = 1;
  int *p = &x;
  *p = 2;
}

void
outer_into_inner_ok (int *param)
{
  int outer = 1;
  int *p = nullptr;
  {
    int *q = &outer;
    *q = 2;
    p = &outer;
    p = param;
  }
}

void
blk_no_dangling_ok ()
{
  int *p = nullptr;
  {
    int x = 1;
    p = std::no_dangling (&x);
  }
}

void
blk_nested_vec_ok ()
{
  std::vector<std::vector<int>> outer;
  {
    std::vector<int> inner{ 1, 2 };
    outer.push_back (std::no_escape (inner));
  }
}
