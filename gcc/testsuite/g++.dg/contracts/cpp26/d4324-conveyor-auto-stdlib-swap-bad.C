// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -D_GLIBCXX_CONVEYOR_ASSERTIONS" }

#include <utility>
#include <concepts>

struct NonConveyor
{
  int v;
  NonConveyor (NonConveyor &&o) : v (o.v) { extern void side (); side (); }
  NonConveyor &operator= (NonConveyor &&o)
  {
    extern void side ();
    side ();
    v = o.v;
    return *this;
  }
};

void
bad_std_swap (NonConveyor &a, NonConveyor &b) conveyor
{
  std::swap (a, b); // { dg-error "not declared .conveyor." }
}

void
bad_ranges_swap (NonConveyor &a, NonConveyor &b) conveyor
{
  std::ranges::swap (a, b); // { dg-error "not declared .conveyor." }
}

void
bad_pair_swap (std::pair<NonConveyor, int> &a,
	       std::pair<NonConveyor, int> &b) conveyor
{
  std::swap (a, b); // { dg-error "not declared .conveyor." }
}
