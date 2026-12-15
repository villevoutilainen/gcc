// D4324: -fcontract-variant-mangling disables the uniform COMDAT guard
// mechanism (including for require_uniform_semantics CCOs like mandatory_v)
// so mixed-hardening builds can coexist via variant symbols.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-variant-mangling -O2" }

#include <contracts>

inline int f (int x) pre<std::contracts::mandatory_v> (x > 0) { return x; }
int use (int x) { return f (x); }

// { dg-final { scan-assembler-not {__contract_guard} } }
