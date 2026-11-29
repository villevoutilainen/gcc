// D4324, QoI: with the default contract options, no symbol gets a
// ".contract_" suffix: the same code as d4324-contract-variant-symbols.C
// keeps today's symbols.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -O1" }

[[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
[[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
struct B { virtual int v (int x) { contract_assert (x > 0); return x; } virtual ~B () = default; };
int use (int x) { B b; return f (x) + g (x) + b.v (x); }

// { dg-final { scan-assembler {_Z1fi:} } }
// { dg-final { scan-assembler {_Z1gi:} } }
// { dg-final { scan-assembler-not {\.contract_} } }
