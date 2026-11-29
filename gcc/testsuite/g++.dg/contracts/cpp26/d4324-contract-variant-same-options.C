// D4324, QoI: the suffix depends only on the contract options, not on
// anything else on the command line or in the translation unit: this is
// d4324-contract-variant-symbols.C's semantic, with a different
// optimization level and other code, and gets the same suffix.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O2" }

[[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
int other () { return 42; }
int use (int x) { return f (x); }

// { dg-final { scan-assembler {_Z1fi\.contract_0cdd4360460aa121:} } }
