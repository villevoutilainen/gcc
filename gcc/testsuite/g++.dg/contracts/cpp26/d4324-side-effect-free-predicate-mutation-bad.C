// D4324: a side_effect_free predicate may not have side effects that
// escape its evaluation, as a conveyor one may not: no direct mutation,
// no non-const member call on an object it didn't create, no pointer to
// non-const to such an object passed on.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

void a1 (int& x) pre<sc::side_effect_free_assert_v> ((x = 5, true)); // { dg-error "assignment to .x. not permitted in a side_effect_free predicate" }
void a2 (int x) pre<sc::side_effect_free_assert_v> ((++x, true)); // { dg-error "not permitted in a side_effect_free predicate" }
int a3 (int x) side_effect_free { contract_assert<sc::side_effect_free_assert_v> ((x = 1, true)); return x; } // { dg-error "assignment to .x. not permitted in a side_effect_free predicate" }
int a4 (int& x) post<sc::side_effect_free_assert_v> (r: (x = r, true)); // { dg-error "assignment to .x. not permitted in a side_effect_free predicate" }

struct C { int v; bool bump () side_effect_free; bool look () const side_effect_free; };
void m1 (C& c) pre<sc::side_effect_free_assert_v> (c.bump ()); // { dg-error "object 'c' is not owned by the calling function, so the non-const member function 'bool C::bump\\(\\)' may not be called on it" }
void m2 (C& c) pre<sc::side_effect_free_assert_v> (c.look ());

bool touch (int *p) side_effect_free;
void p1 (int x) pre<sc::side_effect_free_assert_v> (touch (&x)); // { dg-error "object 'x' is not owned" }

// An ordinary predicate may: it isn't side_effect_free.
void o1 (int x) pre ((x = 5, true));
void o2 (C& c) pre (c.bump ());
