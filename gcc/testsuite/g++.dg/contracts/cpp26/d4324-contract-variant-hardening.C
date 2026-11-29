// D4324, QoI: with -fcontract-variant-mangling and the default contract
// options, the standard library's contract-based hardening makes an inline
// caller of vector::operator[] (and operator[] itself) contract-dependent:
// both get the default options' suffix, so they can't be mixed with the
// copies of a translation unit without hardening, which keep their plain
// symbols (contract-variant-2 in g++.dg/lto runs the two together).
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-variant-mangling -D_GLIBCXX_ASSERTIONS -O0" }
// { dg-skip-if "requires hosted libstdc++" { ! hostedlib } }

#include <vector>
inline int element (std::vector<int> &v, unsigned i) { return v[i]; }
int use (std::vector<int> &v) { return element (v, 1); }

// { dg-final { scan-assembler {_Z7elementRSt6vectorIiSaIiEEj\.contract_de2b14ae7499f907:} } }
// { dg-final { scan-assembler {_ZNSt6vectorIiSaIiEEixEm\.contract_de2b14ae7499f907:} } }
