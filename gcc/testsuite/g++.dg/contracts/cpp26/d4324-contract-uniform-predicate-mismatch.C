// D4324: mismatched predicates on a uniform-semantics inline function fail
// at link time with a multiple-definition error on the strong COMDAT guard.
// { dg-do link { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -O2" }
// { dg-additional-sources "d4324-contract-uniform-predicate-mismatch-aux.cc" }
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
