// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
#include <cstdlib>
import fnptr_contracts;

int
main ()
{
  p (0);
  S s;
  s.fp (0);
  H<int> h;
  h.fp (0);
  via_local (0);	// the precondition
  via_local (6);	// the postcondition: 12 is not less than 10
  via_local (1);	// neither
  if (violations != 5)
    abort ();
}
