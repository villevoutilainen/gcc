// gimple_object_address_plugin.cc: under -fcontract-analysis-proofs=plugin
// the side_effect_free side-effect checks -- a predicate's writes, Q2 --
// are the engine's, mandatory, as in the built-in mode: the plugin makes
// no UB checks for side_effect_free code either.
// { dg-do compile }
// { dg-options "-std=c++26 -fcontracts -fcontract-control-objects -fcontract-analysis-engine=gimple -fcontract-analysis-proofs=plugin" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }

#include <contracts>
namespace sc = std::contracts;

struct T { int v; };
struct H { T *ptr; };
int use_mut (T& x) side_effect_free;

void assign_ref (int &r) pre<sc::side_effect_free_assert_v> ((r = 5, true)) {} // { dg-error "assignment to .r. not permitted in a side_effect_free predicate" }
int reject_field (H& h) side_effect_free { return use_mut (*h.ptr); } // { dg-error "not owned" }
int walked (T& y, int *p, int a, int b) side_effect_free { return use_mut (y) + *p + a / b; }
