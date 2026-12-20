// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-analysis-engine=gimple -fcontract-conveyor-proofs" }

#include <contracts>

struct Vec {
  int n;
  int size () const conveyor { return n; }
};

int helper_le (int x, int y) conveyor
  pre<std::contracts::conveyor_assert_v> (x <= y)
{ return x; }

int helper_lt (int x, int y) conveyor
  pre<std::contracts::conveyor_assert_v> (x < y)
{ return x; }

int helper_call_lt (int i, const Vec &v) conveyor
  pre<std::contracts::conveyor_assert_v> (i < v.size ())
{ return i; }

int
bad_diamond_needs_lt (int a, int b, bool c) conveyor
{
  if (c)
    {
      if (!(a < b))
	return 0;
    }
  else
    {
      if (!(a <= b))
	return 0;
    }
  return helper_lt (a, b); // { dg-warning "cannot verify" }
}

int
bad_diamond_lt_gt (int a, int b, bool c) conveyor
{
  if (c)
    {
      if (!(a < b))
	return 0;
    }
  else
    {
      if (!(a > b))
	return 0;
    }
  return helper_le (a, b); // { dg-warning "cannot verify" }
}

int
bad_call_rel_needs_lt (int i, const Vec &v, bool c) conveyor
{
  if (c)
    {
      if (i < v.size ())
	;
      else
	return 0;
    }
  else
    {
      if (i == v.size ())
	;
      else
	return 0;
    }
  return helper_call_lt (i, v); // { dg-warning "cannot verify" }
}
