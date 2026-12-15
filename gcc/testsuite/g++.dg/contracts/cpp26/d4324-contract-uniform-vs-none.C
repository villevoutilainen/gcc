// D4324: -fcontract-uniform-check=full catches an ODR violation between an
// inline function with a contract and one completely without contracts.
// { dg-do link { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-uniform-check=full -O2" }
// { dg-additional-sources "d4324-contract-uniform-vs-none-aux.cc" }
// { dg-message "multiple definition" "" { target *-*-* } 0 }
// { dg-prune-output "ld returned" }

#include <contracts>

inline int f (int x) pre<std::contracts::mandatory_v> (x > 0) { return x; }
int other (int);

int
main ()
{
  return f (2) + other (2) - 4;
}
