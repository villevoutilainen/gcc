// D4324: a side_effect_free body walked only for its calls' ownership
// checks (Q2) gets the same answers as a full walk (one forced here by a
// precondition), and reports nothing but Q2.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

struct T { int v; };
struct H { T *ptr; T t; };

int use_mut (T& x) side_effect_free;

int full_direct (H& h) side_effect_free pre<sc::side_effect_free_assert_v> (true) { return use_mut (*h.ptr); } // { dg-error "not owned" }
int fast_direct (H& h) side_effect_free { return use_mut (*h.ptr); } // { dg-error "not owned" }
int full_ref (H& h) side_effect_free pre<sc::side_effect_free_assert_v> (true) { T &r = *h.ptr; return use_mut (r); } // { dg-error "not owned" }
int fast_ref (H& h) side_effect_free { T &r = *h.ptr; return use_mut (r); } // { dg-error "not owned" }
int fast_param (T& y) side_effect_free { T &r = y; return use_mut (r); }
int fast_local (int a) side_effect_free { T t { a }; return use_mut (t); }
int fast_member (H& h) side_effect_free { return use_mut (h.t); }
int fast_ub (T& y, int *p, int a, int b) side_effect_free { return use_mut (y) + *p + a / b; }
