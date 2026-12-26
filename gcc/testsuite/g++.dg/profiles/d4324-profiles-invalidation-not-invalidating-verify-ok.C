// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "cstddef")]];

#include <cstddef>

struct ToyVec
{
  int *ptr = nullptr;
  int count = 0;

  int size () const { return count; }
  int *data [[not_invalidating]] () { return ptr; }
  int &operator[] [[not_invalidating]] (std::size_t i) { return ptr[i]; }
  int *begin [[not_invalidating]] () { return ptr; }
  void push_back (int x);

  void set_count [[not_invalidating]] (int c) { count = c; }
  int &first [[not_invalidating]] () { return (*this)[0]; }
  int inspect_chain [[not_invalidating]] ()
  {
    set_count (size ());
    return first ();
  }
};

void
free_leaf (ToyVec *v [[not_invalidating]])
{
  (*v)[0] = v->size ();
}

void
free_mid (ToyVec &v [[not_invalidating]])
{
  free_leaf (&v);
}

void
free_read_const (const ToyVec &v)
{
  (void) v.size ();
}

struct Wrapper
{
  ToyVec vec;
  void chain_ok [[not_invalidating]] ()
  {
    free_mid (vec);
    free_read_const (vec);
    vec[0] = 7;
  }
};

void
fill (ToyVec &v [[not_invalidating]], int x)
{
  v[0] = x;
}

void
mutate_other (ToyVec &keep [[not_invalidating]], ToyVec &mod)
{
  ToyVec local;
  local.push_back (1);
  mod.push_back (keep.size ());
  keep[0] = 5;
}

void
local_alias_ok (ToyVec &v [[not_invalidating]])
{
  ToyVec *p = &v;
  ToyVec &r = v;
  (*p)[0] = r.size ();
}

void
reseat_ptr (int *p [[not_invalidating]], int *other)
{
  *p = 1;
  p = other;
  *p = 2;
}

struct LowLevel
{
  int *ptr = nullptr;
  [[profiles::suppress(std::invalidation)]]
  void internal_ok [[not_invalidating]] ()
  {
    ptr = nullptr;
  }
};

struct Helper
{
  int acc = 0;
  void read_from (ToyVec &src [[not_invalidating]])
  {
    acc = src[0] + src.size ();
  }
};

void
chain_through_member_param (Helper &h, ToyVec &v [[not_invalidating]])
{
  h.read_from (v);
}

template <class C>
void
t_leaf (C &c [[not_invalidating]])
{
  c[0] = c.size ();
}

template <class C>
void
t_mid (C &c [[not_invalidating]])
{
  t_leaf (c);
}

struct OutOfLine
{
  ToyVec v;
  void ok [[not_invalidating]] ();
};

void
OutOfLine::ok ()
{
  fill (v, 3);
}

void
caller_end_to_end (Helper &h)
{
  ToyVec v;
  int *p = v.begin ();
  free_mid (v);
  fill (v, 99);
  t_mid (v);
  chain_through_member_param (h, v);
  *p = 42;
}
