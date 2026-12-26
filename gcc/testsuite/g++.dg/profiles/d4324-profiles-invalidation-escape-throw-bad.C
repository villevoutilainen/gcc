// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <vector>

struct Holder
{
  int *p = nullptr;
};

struct NonTrivialExc
{
  int *p;
  explicit NonTrivialExc (int *);
  NonTrivialExc (const NonTrivialExc &);
  ~NonTrivialExc ();
};

void
throw_ptr ()
{
  int x = 1;
  throw &x; // { dg-error "throwing a pointer or object" }
}

void
throw_holder ()
{
  int x = 1;
  Holder h{ &x };
  throw h; // { dg-error "throwing a pointer or object" }
}

void
throw_nontriv ()
{
  int x = 1;
  throw NonTrivialExc (&x); // { dg-error "throwing a pointer or object" }
}

void
throw_vec ()
{
  int x = 1;
  throw std::vector<int *>{ &x }; // { dg-error "throwing a pointer or object" }
}
