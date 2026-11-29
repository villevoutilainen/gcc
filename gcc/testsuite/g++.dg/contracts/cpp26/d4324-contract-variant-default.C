// D4324, QoI: with -fcontract-variant-mangling, the default contract options
// get a suffix of their own too (.contract_ and the first half of the MD5 of
// "default\n"): code depending on them must not be mixed with code that has
// no contracts at all, such as a translation unit without the standard
// library's contract-based hardening.  A function without contracts keeps
// its symbol.  (Without the option, nothing is renamed:
// d4324-contract-variant-off.C.)
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -O1" }

[[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
[[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
[[gnu::noinline]] inline int h (int x) { return x + 1; }
struct B { virtual int v (int x) { contract_assert (x > 0); return x; } virtual ~B () = default; };
[[gnu::noinline]] inline int callv (B &b, int x) { return b.v (x); }
int use (int x) { B b; return f (x) + g (x) + h (x) + callv (b, x); }

// { dg-final { scan-assembler {_Z1fi\.contract_de2b14ae7499f907:} } }
// { dg-final { scan-assembler {_Z1gi\.contract_de2b14ae7499f907:} } }
// { dg-final { scan-assembler {_ZN1B1vEi\.contract_de2b14ae7499f907:} } }
// { dg-final { scan-assembler {_ZTV1B\.contract_de2b14ae7499f907:} } }
// { dg-final { scan-assembler {_Z1hi:} } }
// { dg-final { scan-assembler-not {_Z1hi\.contract_} } }
