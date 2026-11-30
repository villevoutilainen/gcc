// P4426: a function pointer declared at block scope with a postcondition
// that binds the result. Its result variable was parsed with the enclosing
// function as its context; the synthesized check function remaps it to a
// copy of its own (this crashed the compiler, in rebuild_postconditions).
// { dg-do run { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

#include <contracts>
#include <cstdlib>
namespace sc = std::contracts;

int violations;
struct count {
  static constexpr bool is_ignored (sc::assertion_static_info) { return false; }
  static constexpr bool constify (sc::assertion_static_info) { return false; }
  static constexpr bool assumable (sc::assertion_static_info) { return false; }
  void operator() (const sc::assertion_context& ctx) const
  { if (!ctx.check ()) ++violations; }
};
inline constexpr count count_v{};
int twice (int x) { return 2 * x; }

int
via_local (int x)
{
  int (*lp) (int a) pre<count_v>(a > 0) post<count_v>(r: r < 10) = twice;
  return lp (x);
}

int
main ()
{
  via_local (6);	// the postcondition: 12 is not less than 10
  via_local (0);	// the precondition
  via_local (1);
  if (violations != 2)
    abort ();
}
