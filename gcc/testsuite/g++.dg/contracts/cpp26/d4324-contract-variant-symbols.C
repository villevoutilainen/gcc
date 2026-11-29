// D4324, QoI: with -fcontract-variant-mangling and non-default contract
// options, the vague-linkage
// functions whose code depends on them get symbols of their own, the
// ordinary one with ".contract_<hash of the options>" appended: a
// function with a contract_assert, one calling it out of line (whose code
// differs by the variant it calls), a template instantiation, an inline
// virtual function, and the COMDAT virtual table referring to it, with the
// destructors storing that table.  Not renamed: a function independent of
// the options, its local static, a virtual call (dispatch decides),
// typeinfo, and a function with a strong definition.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O1" }

[[gnu::noinline]] inline int counter () { static int n; return ++n; }
[[gnu::noinline]] inline int f (int x) { counter (); contract_assert (x > 0); return x; }
[[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
template<class T> [[gnu::noinline]] T tf (T x) { contract_assert (x > 0); return x; }
struct B { virtual int v (int x) { contract_assert (x > 0); return x; } virtual ~B () = default; };
[[gnu::noinline]] inline int callv (B &b, int x) { return b.v (x); }

int strong (int x) { contract_assert (x > 0); return x; }
int use (int x) { B b; return f (x) + g (x) + tf (x) + callv (b, x) + strong (x); }

// { dg-final { scan-assembler {_Z1fi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z1gi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z2tfIiET_S0_\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZN1B1vEi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZTV1B\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZN1BD2Ev\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {\.section[^\n]*comdat} } }
// { dg-final { scan-assembler {_Z7counterv:} } }
// { dg-final { scan-assembler {_ZZ7countervE1n:} } }
// { dg-final { scan-assembler {_Z5callvR1Bi:} } }
// { dg-final { scan-assembler {_ZTI1B:} } }
// { dg-final { scan-assembler {_Z6strongi:} } }
// { dg-final { scan-assembler-not {_Z7counterv\.contract_} } }
// { dg-final { scan-assembler-not {_ZZ7countervE1n\.contract_} } }
// { dg-final { scan-assembler-not {_Z5callvR1Bi\.contract_} } }
// { dg-final { scan-assembler-not {_ZTI1B\.contract_} } }
// { dg-final { scan-assembler-not {_Z6strongi\.contract_} } }
