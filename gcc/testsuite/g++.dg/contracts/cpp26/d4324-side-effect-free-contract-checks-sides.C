// D4324: a caller-side check made by a side_effect_free caller is part of
// its code and must be a side_effect_free or conveyor check; one made by
// an ordinary caller can be anything.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontracts-client-check=pre -fcontracts-definition-check=off" }
#include <contracts>
namespace sc = std::contracts;

int d (int x) side_effect_free pre (x > 0) { return x; }
int k (int x) conveyor pre<sc::conveyor_assert_v> (x > 0);

int s1 (int x) side_effect_free { return d (x); } // { dg-error "precondition of 'int d\\(int\\)' is checked by its caller, a side_effect_free function or predicate, but does not have a side_effect_free or conveyor control object" }
int s2 (int x) side_effect_free { return k (x); }
int ord (int x) { return d (x); }
