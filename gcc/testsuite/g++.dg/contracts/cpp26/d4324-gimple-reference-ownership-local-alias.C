// D4324/P2680 Q2, the GIMPLE engine: a local pointer or reference bound to what the function
// doesn't own -- a pointer member's pointee, here -- doesn't own it
// either, however it is bound: binding it to a local first used to
// launder it into an owned one.  Both levels, conveyor and
// side_effect_free.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-analysis-engine=gimple" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>
namespace sc = std::contracts;

struct T { int v; };
struct H { T *ptr; T t; };

int sef_mut (T& x) side_effect_free;
int conv_mut (T& x) conveyor;

int s_ptr (H& h) side_effect_free { T *q = h.ptr; return sef_mut (*q); } // { dg-error "argument '\\* q' is not owned by the calling function" }
int s_ref (H& h) side_effect_free { T &r = *h.ptr; return sef_mut (r); } // { dg-error "is not owned by the calling function" }
int s_asg (H& h, T *q) side_effect_free { q = h.ptr; return sef_mut (*q); } // { dg-error "argument '\\* q' is not owned by the calling function" }
int c_ref (H& h) conveyor
  pre<sc::never_proven_conveyor_v> (std::is_object_address (h.ptr))
{ T &r = *h.ptr; return conv_mut (r); } // { dg-error "is not owned by the calling function" }

// What the function owns stays owned through a local.
int ok_param (T& y) side_effect_free { T &r = y; return sef_mut (r); }
int ok_member (H& h) side_effect_free { T &r = h.t; return sef_mut (r); }
int ok_local (int a) side_effect_free { T t { a }; T *q = &t; return sef_mut (*q); }
int ok_cond (T& y, T& z, bool c) side_effect_free { T &r = c ? y : z; return sef_mut (r); }
