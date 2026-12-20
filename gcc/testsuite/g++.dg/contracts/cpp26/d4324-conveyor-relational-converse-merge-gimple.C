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

int helper_ge (int x, int y) conveyor
  pre<std::contracts::conveyor_assert_v> (x >= y)
{ return x; }

int helper_call_le (int i, const Vec &v) conveyor
  pre<std::contracts::conveyor_assert_v> (i <= v.size ())
{ return i; }

int helper_cc_le (const Vec &a, const Vec &b) conveyor
  pre<std::contracts::conveyor_assert_v> (a.size () <= b.size ())
{ return a.size (); }

int
ok_branch_gt (int a, int b) conveyor
{
  if (a > b)
    return helper_le (b, a);
  return helper_le (a, b);
}

int
ok_branch_lt (int a, int b) conveyor
{
  if (b < a)
    return helper_le (b, a);
  return helper_le (a, b);
}

int
ok_self_trust_converse (int a, int b) conveyor
  pre<std::contracts::conveyor_assert_v> (a > b)
{
  return helper_le (b, a);
}

void
ok_assert_converse (int a, int b) conveyor
{
  if (a > b)
    contract_assert<std::contracts::conveyor_assert_v> (b < a);
}

int
ok_diamond_lt_le (int a, int b, bool c) conveyor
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
  contract_assert<std::contracts::conveyor_assert_v> (a <= b);
  return helper_le (a, b);
}

int
ok_diamond_lt_eq (int a, int b, bool c) conveyor
{
  if (c)
    {
      if (a < b)
	;
      else
	return 0;
    }
  else
    {
      if (a == b)
	;
      else
	return 0;
    }
  contract_assert<std::contracts::conveyor_assert_v> (a <= b);
  return helper_le (a, b);
}

int
ok_diamond_gt_eq (int a, int b, bool c) conveyor
{
  if (c)
    {
      if (a > b)
	;
      else
	return 0;
    }
  else
    {
      if (a == b)
	;
      else
	return 0;
    }
  return helper_ge (a, b);
}

int
ok_diamond_converse_merge (int a, int b, bool c) conveyor
{
  if (c)
    {
      if (!(a < b))
	return 0;
    }
  else
    {
      if (!(b >= a))
	return 0;
    }
  contract_assert<std::contracts::conveyor_assert_v> (a <= b);
  return helper_le (a, b);
}

int
ok_call_rel_diamond (int i, const Vec &v, bool c) conveyor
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
  return helper_call_le (i, v);
}

int
ok_cc_converse (const Vec &a, const Vec &b) conveyor
{
  if (a.size () > b.size ())
    return helper_cc_le (b, a);
  return helper_cc_le (a, b);
}

int
ok_cc_self_trust_converse (const Vec &a, const Vec &b) conveyor
  pre<std::contracts::conveyor_assert_v> (a.size () > b.size ())
{
  return helper_cc_le (b, a);
}

int
ok_cc_diamond_converse (const Vec &a, const Vec &b, bool c) conveyor
{
  if (c)
    {
      if (!(a.size () < b.size ()))
	return 0;
    }
  else
    {
      if (!(b.size () >= a.size ()))
	return 0;
    }
  return helper_cc_le (a, b);
}
