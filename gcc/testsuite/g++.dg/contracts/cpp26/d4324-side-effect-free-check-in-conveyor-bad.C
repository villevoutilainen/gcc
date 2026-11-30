// D4324: a side_effect_free check is not enough in a conveyor function's
// code, nor in a conveyor caller's caller-side checks.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

int f1 (int x) conveyor { contract_assert<sc::side_effect_free_assert_v> (x > 0); return x; } // { dg-error "'contract_assert' in conveyor function 'int f1\\(int\\)' does not have a conveyor control object" }
// { dg-message "a 'side_effect_free' control object is not enough in a conveyor function or predicate" "" { target *-*-* } .-1 }
int f2 (int x) conveyor pre<sc::side_effect_free_assert_v> (x > 0) { return x; } // { dg-error "precondition of conveyor function 'int f2\\(int\\)' is checked in its definition but does not have a conveyor control object" }
