// { dg-additional-options "-fmodules -fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore -O1" }
// { dg-require-effective-target c++26 }
import N;

int use2 (int x) { return f2 (x); }

// { dg-final { scan-assembler {_ZW1N2f2i\.contract_de2b14ae7499f907:} } }
