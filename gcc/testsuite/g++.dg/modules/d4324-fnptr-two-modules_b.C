// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
module;
#include "d4324-fnptr-two-modules.h"
export module fnptr_two_b;
// { dg-module-cmi fnptr_two_b }

export inline int via_b (int x)
{
  int (*lp) (int b) pre<count_v>(b != 3) = twice;
  return lp (x);
}
