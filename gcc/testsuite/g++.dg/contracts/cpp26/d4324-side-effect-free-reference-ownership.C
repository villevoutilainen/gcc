// D4324: Q2 for side_effect_free: a side_effect_free function may re-lend
// what it received through a non-const reference to a side_effect_free or
// conveyor callee, not an object it didn't receive.  Its body is walked
// for this, but gets none of conveyor's checks against UB.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>

struct T { int v; };
struct H { T *ptr; };

int use_mut (T& x) side_effect_free;
int use_mut_conv (T& x) conveyor;

int accept_ref (T& y) side_effect_free { return use_mut (y); }
int accept_ptr (T* p) side_effect_free { return use_mut (*p); }
int reject_field (H& h) side_effect_free { return use_mut (*h.ptr); } // { dg-error "not owned" }

// Walked, and still no UB checks: a dereference, a division, an index,
// an addition that may overflow.
int walked (T& y, int *p, int a, int b, int i) side_effect_free
{
  int arr[3] = {1, 2, 3};
  return use_mut (y) + *p + a / b + arr[i] + (a + b);
}
