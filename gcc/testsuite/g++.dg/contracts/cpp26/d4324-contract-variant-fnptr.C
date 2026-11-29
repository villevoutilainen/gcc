// D4324, QoI: with -fcontract-variant-mangling, a call through a function
// pointer declared with contracts may check them at the call, so the
// calling inline function is a variant -- also when this translation
// unit's ignore checks nothing there, and nothing in its code shows the
// dependence.  A call through a pointer without contracts does not.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore -O1" }

extern int (*p) (int a) pre (a > 0);
extern int (*q) (int a);
[[gnu::noinline]] inline int callp (int x) { return p (x); }
[[gnu::noinline]] inline int callq (int x) { return q (x); }
int use (int x) { return callp (x) + callq (x); }

// { dg-final { scan-assembler {_Z5callpi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z5callqi:} } }
// { dg-final { scan-assembler-not {_Z5callqi\.contract_} } }
