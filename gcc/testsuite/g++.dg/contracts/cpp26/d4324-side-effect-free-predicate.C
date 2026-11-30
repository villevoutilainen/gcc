// D4324: a side_effect_free control object (is_side_effect_free) makes
// its predicate follow the side_effect_free rules: no side effects, no
// checks against undefined behavior.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

int g;
bool sef (int x) side_effect_free;
bool conv (int x) conveyor;
bool plain (int x);
struct B { int i; };
struct D : B { int j; };

void p1 (int x) pre<sc::side_effect_free_assert_v> (sef (x) && conv (x));
void p2 (int x) pre<sc::side_effect_free_assert_v> (plain (x)); // { dg-error "call to 'bool plain\\(int\\)', which is not declared 'side_effect_free' or 'conveyor', not permitted in a side_effect_free function or predicate" }
void p3 (int x) pre<sc::side_effect_free_assert_v> (x == g); // { dg-error "use of non-const variable 'g' with static storage duration not permitted in a side_effect_free function or predicate" }
void p4 (int *p) pre<sc::side_effect_free_assert_v> ((delete p, true)); // { dg-error "'delete'-expression not permitted in a side_effect_free function or predicate" }

// No UB checks: a downcast, a pointer comparison.
void u1 (B *b) pre<sc::side_effect_free_assert_v> (static_cast<D *> (b) != nullptr);
void u2 (int *a, int *b) pre<sc::side_effect_free_assert_v> (a < b);

// A conveyor predicate may not call a side_effect_free function.
void c1 (int x) pre<sc::conveyor_assert_v> (sef (x)); // { dg-error "call to 'bool sef\\(int\\)', which is not declared 'conveyor', not permitted in a conveyor function or predicate" }
// { dg-message "carries no guarantee that it is free of undefined behavior" "" { target *-*-* } 11 }

// In a side_effect_free function's body.
int f1 (int x) side_effect_free { contract_assert<sc::side_effect_free_assert_v> (sef (x)); return x; }
int f2 (int x) side_effect_free pre<sc::side_effect_free_assert_v> (x > 0) { return x; }
