// D4324, QoI: a function calling a function with contracts may check them
// at the call, so with non-default contract options its code depends on
// them: an inline caller of a precondition-carrying function is a variant,
// whether or not this translation unit's options check at the caller.  The
// callee, defined elsewhere, keeps its symbol.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontracts-client-check=pre -O1" }

int h (int x) pre (x > 0);
[[gnu::noinline]] inline int k (int x) { return h (x); }
int use (int x) { return k (x); }

// { dg-final { scan-assembler {_Z1ki\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z1hi} } }
// { dg-final { scan-assembler-not {_Z1hi\.contract_} } }
