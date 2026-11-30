// D4324: a contract check that is part of a conveyor function's code
// must be a conveyor check, whether or not it is ignored: a
// contract_assert in its body, and its own preconditions and
// postconditions when they are checked on the definition side (the
// default).
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
#include <contracts>
namespace sc = std::contracts;

int f1 (int x) conveyor pre (x > 0) { return x; } // { dg-error "precondition of conveyor function 'int f1\\(int\\)' is checked in its definition but does not have a conveyor control object" }
// { dg-message "must be a conveyor check, whether or not it is ignored" "" { target *-*-* } .-1 }
int f2 (int x) conveyor pre<sc::controls::ignore_v> (x > 0) { return x; } // { dg-error "precondition of conveyor function" }
int f3 (int x) conveyor post (r: r > 0) { return x; } // { dg-error "postcondition of conveyor function" }
int f4 (int x) conveyor { contract_assert (x > 0); return x; } // { dg-error "'contract_assert' in conveyor function 'int f4\\(int\\)' does not have a conveyor control object" }
int f5 (int x) conveyor { contract_assert<sc::controls::ignore_v> (x > 0); return x; } // { dg-error "'contract_assert' in conveyor function" }

template<typename T>
int t (T x) conveyor { contract_assert (x > 0); return x; } // { dg-error "'contract_assert' in conveyor function 'int t\\(T\\) \\\[with T = int\\\]'" }
int ti = t (1);

// Conveyor checks are fine.
int g1 (int x) conveyor pre<sc::conveyor_assert_v> (x > 0) { return x; }
int g2 (int x) conveyor { contract_assert<sc::conveyor_assert_v> (x > 0); return x; }
// So is anything in an ordinary function.
int g3 (int x) pre (x > 0) { contract_assert (x > 0); return x; }
// A conveyor function's declaration alone has no definition-side check.
int g4 (int x) conveyor pre (x > 0);
