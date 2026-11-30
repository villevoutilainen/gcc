// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
#include "d4324-fnptr-two-modules.h"
#include <cstdlib>
import fnptr_two_a;
import fnptr_two_b;

int
main ()
{
  int (*mine) (int c) pre<count_v>(c != 7) = twice;
  via_a (0);
  via_b (3);
  mine (7);
  via_a (1);
  via_b (1);
  mine (1);
  if (violations != 3)
    abort ();
}
