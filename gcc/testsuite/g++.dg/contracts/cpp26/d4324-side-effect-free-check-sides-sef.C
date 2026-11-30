// D4324: a side_effect_free caller may make caller-side checks with a
// side_effect_free control object; a conveyor caller may not.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontracts-client-check=pre -fcontracts-definition-check=off" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

int d (int x) side_effect_free pre<sc::side_effect_free_assert_v> (x > 0) { return x; }

int s1 (int x) side_effect_free { return d (x); }

int k (int x) conveyor pre<sc::side_effect_free_assert_v> (x > 0);
int c1 (int x) conveyor { return k (x); } // { dg-error "precondition of 'int k\\(int\\)' is checked by its caller, a conveyor function or predicate, but does not have a conveyor control object" }
// { dg-message "a 'side_effect_free' control object is not enough" "" { target *-*-* } .-2 }
int s2 (int x) side_effect_free { return k (x); }
int o (int x) { return d (x) + k (x); }
