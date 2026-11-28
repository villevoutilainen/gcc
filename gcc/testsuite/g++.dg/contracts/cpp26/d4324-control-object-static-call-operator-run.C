// D4324: a control object's operator() may be static: it is called as any
// static member function is, with no object argument, in both of its forms
// (the context alone, or the context followed by the condition's
// operands), at run time and in constant evaluation.
// { dg-do run { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }

#include <contracts>

namespace sc = std::contracts;

int plain_calls, operand_calls, operand_sum;

struct base
{
  static constexpr bool is_ignored (sc::assertion_static_info) noexcept { return false; }
  static constexpr bool constify (sc::assertion_static_info) noexcept { return false; }
};

struct plain : base
{
  static constexpr void operator() (const sc::assertion_context& c)
  {
    if (!c.check ())
      {
	if consteval { }
	else { ++plain_calls; }
      }
  }
};
inline constexpr plain plain_v {};

struct with_operands : base
{
  static void operator() (const sc::assertion_context& c)
  { (void) c.check (); }
  static void operator() (const sc::assertion_context& c, const int& a,
			  const int& b)
  {
    if (!c.check ())
      {
	++operand_calls;
	operand_sum = a + b;
      }
  }
};
inline constexpr with_operands with_operands_v {};

int f (int x) pre<plain_v> (x > 0) { return x; }
int g (int x, int y) pre<with_operands_v> (x > y) { return x; }
void h (int x) { contract_assert<plain_v> (x != 3); }

constexpr int k (int x) pre<plain_v> (x >= 0) { return x; }
static_assert (k (2) == 2);

int
main ()
{
  f (1);
  f (0);
  h (3);
  if (plain_calls != 2)
    __builtin_abort ();
  g (1, 5);
  if (operand_calls != 1 || operand_sum != 6)
    __builtin_abort ();
}
