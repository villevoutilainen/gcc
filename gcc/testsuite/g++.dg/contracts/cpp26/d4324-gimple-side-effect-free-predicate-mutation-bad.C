// D4324: the GIMPLE engine rejects a side_effect_free contract condition
// that modifies something its own evaluation didn't create, like the AST
// engine -- and, unlike for a conveyor one, says nothing about overflow.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-analysis-engine=gimple" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
using namespace std::contracts;

struct S { int v; };

void assign_ref (int &r) pre<side_effect_free_assert_v> ((r = 5, true)) {} // { dg-error "assignment to .r. not permitted in a side_effect_free predicate" }
void increment (int &r) pre<side_effect_free_assert_v> (++r > 0) {} // { dg-error "increment of .r. not permitted in a side_effect_free predicate" }
void decrement (int &r) pre<side_effect_free_assert_v> (r-- > 0) {} // { dg-error "decrement of .r. not permitted in a side_effect_free predicate" }
void field (S &s) pre<side_effect_free_assert_v> ((s.v = 1, true)) {} // { dg-error "assignment to .s.S::v. not permitted in a side_effect_free predicate" }
void ok (int x) pre<side_effect_free_assert_v> ([] (int y) { return ++y > 0; } (x)) {}
