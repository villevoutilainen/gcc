// D4324: mismatched uniform CCOs on an inline function fail at link time.
// { dg-do link { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -O2" }
// { dg-additional-sources "d4324-contract-uniform-cco-mismatch-aux.cc" }
// { dg-message "multiple definition" "" { target *-*-* } 0 }
// { dg-prune-output "ld returned" }

#include <contracts>

struct cco_a : std::contracts::mandatory {};
inline constexpr cco_a a_v{};

inline int f (int x) pre<a_v> (x > 0) { return x; }
int other (int);

int
main ()
{
  return f (2) + other (2) - 4;
}
