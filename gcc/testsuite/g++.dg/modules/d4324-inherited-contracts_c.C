// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects -fcontract-evaluation-semantic=observe" }
// { dg-require-effective-target c++26 }
#include <contracts>
#include <cstdlib>
import inherited_base;
import inherited_mid;

int violations;
void handle_contract_violation (const std::contracts::contract_violation&)
{ ++violations; }

int
main ()
{
  Mid m;
  Base& b = m;
  m.g (1);	// the inherited precondition, by the caller and in the definition
  m.g (2);	// the inherited postcondition, likewise
  b.g (1);	// through the base, likewise
  if (violations != 6)
    abort ();
  Mid2 m2;
  m2.g (1);	// base_contract<Base> (): x != 1
  m2.g (5);	// x != 5
  m2.g (3);
  if (violations != 10)
    abort ();
}
