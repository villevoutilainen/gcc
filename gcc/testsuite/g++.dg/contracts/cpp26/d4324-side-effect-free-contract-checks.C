// D4324: a contract check that is part of a side_effect_free function's
// code must be a side_effect_free or conveyor check, ignored or not; one
// in a conveyor function must be a conveyor check.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
#include <contracts>
namespace sc = std::contracts;

int f1 (int x) side_effect_free pre (x > 0) { return x; } // { dg-error "precondition of side_effect_free function 'int f1\\(int\\)' is checked in its definition but does not have a side_effect_free or conveyor control object" }
// { dg-message "must be a side_effect_free or conveyor check, whether or not it is ignored" "" { target *-*-* } .-1 }
int f2 (int x) side_effect_free pre<sc::controls::ignore_v> (x > 0) { return x; } // { dg-error "precondition of side_effect_free function" }
int f3 (int x) side_effect_free post (r: r > 0) { return x; } // { dg-error "postcondition of side_effect_free function" }
int f4 (int x) side_effect_free { contract_assert (x > 0); return x; } // { dg-error "'contract_assert' in side_effect_free function 'int f4\\(int\\)' does not have a side_effect_free or conveyor control object" }

// Conveyor checks are fine.
int g1 (int x) side_effect_free pre<sc::conveyor_assert_v> (x > 0) { return x; }
int g2 (int x) side_effect_free { contract_assert<sc::conveyor_assert_v> (x > 0); return x; }
