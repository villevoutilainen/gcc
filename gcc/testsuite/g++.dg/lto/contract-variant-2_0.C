// D4324, QoI: with -fcontract-variant-mangling, the default contract options
// have a suffix of their own too, so a translation unit with the standard
// library's contract-based hardening (_2, -D_GLIBCXX_ASSERTIONS) keeps its
// own copies of element () and vector::operator[] even though its contract
// options are the default ones: the linker can't replace them with the
// unchecked copies of a translation unit without hardening (_1), linked
// first.  The hardened access must be diagnosed (and terminate).
// { dg-lto-do run }
// { dg-lto-options {{-O0 -std=c++26 -fcontracts -fcontract-control-objects -fcontract-variant-mangling} {-O0 -flto -std=c++26 -fcontracts -fcontract-control-objects -fcontract-variant-mangling}} }
// { dg-require-effective-target hostedlib }

#include <csignal>
#include <cstdlib>
#include "contract-variant-2.h"

static volatile bool expecting;

extern "C" void
on_abort (int)
{
  std::_Exit (expecting ? 0 : 2);
}

int
main ()
{
  std::signal (SIGABRT, on_abort);
  std::vector<int> v (2);
  v.reserve (8);  // keep the out-of-range accesses inside the allocation
  via_plain (v, 5);
  expecting = true;
  via_hardened (v, 5);
  return 1;  // not diagnosed
}
