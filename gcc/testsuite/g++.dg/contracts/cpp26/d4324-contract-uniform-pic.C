// D4324: under -fPIC -fvisibility=hidden, the 8-byte hash guard is still
// exported with default visibility and verified through the GOT in .init_array
// so ELF dynamic loading (DT_NEEDED / dlopen) traps on mismatched DSOs.
// { dg-do compile { target { c++26 && fpic } } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fPIC -fvisibility=hidden -O2" }

#include <contracts>

inline int f (int x) pre<std::contracts::mandatory_v> (x > 0) { return x; }

int
use (int x)
{
  return f (x);
}

// { dg-final { scan-assembler {\.globl\t_Z1fi\.__contract_guard} } }
// { dg-final { scan-assembler {\.size\t_Z1fi\.__contract_guard, 8} } }
// { dg-final { scan-assembler {\.section\t\.init_array} } }
// { dg-final { scan-assembler {_Z1fi\.__contract_guard@GOTPCREL} { target { x86_64-*-linux* } } } }
// { dg-final { scan-assembler-not {\.hidden\t_Z1fi\.__contract_guard} } }
