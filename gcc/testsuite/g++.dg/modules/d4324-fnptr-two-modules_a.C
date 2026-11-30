// { dg-module-do run }
// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
// P4426: two modules whose exported inline functions call synthesized
// check functions, and an importer with check functions of its own: each
// module's check functions have names of their own, so an importer of
// both doesn't merge one module's with the other's.
module;
#include "d4324-fnptr-two-modules.h"
export module fnptr_two_a;
// { dg-module-cmi fnptr_two_a }

export inline int via_a (int x)
{
  int (*lp) (int a) pre<count_v>(a > 0) = twice;
  return lp (x);
}
