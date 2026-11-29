// D4324, QoI: translation units built with different contract evaluation
// semantics each get their own out-of-line copies of the inline functions
// (and template instantiations, and COMDAT virtual tables) whose code
// depends on the semantic: those of a translation unit with non-default
// contract options have their symbols suffixed with ".contract_<hash>", so
// the linker cannot replace one translation unit's copy with another's.
// This translation unit has the default options (enforce), _1 ignore, _2
// observe; each calls the shared functions with a violating argument.
// Function-local statics stay shared (counter).
// { dg-lto-do run }
// { dg-lto-options {{-O1 -std=c++26 -fcontracts -fcontract-variant-mangling} {-O1 -flto -std=c++26 -fcontracts -fcontract-variant-mangling}} }
// { dg-require-effective-target hostedlib }

#include <contracts>
#include <cstdlib>
#include "contract-variant-1.h"

int observed;

void
handle_contract_violation (const std::contracts::contract_violation &v)
{
  using std::contracts::evaluation_semantic;
  if (v.semantic () == evaluation_semantic::observe)
    {
      ++observed;
      return;
    }
  // Enforced: only this translation unit's copies enforce.  Each of the
  // three calls of all () called f twice, the last stopping in the first.
  if (v.semantic () == evaluation_semantic::enforce)
    std::exit (observed == 4 && counter () == 6 ? 0 : 1);
  std::abort ();
}

int via_default (int x) { return all (x); }

int
main ()
{
  via_ignore (0);
  if (observed != 0)
    std::abort ();
  via_observe (0);
  if (observed != 4)
    std::abort ();
  via_default (0);
  std::abort ();
}
