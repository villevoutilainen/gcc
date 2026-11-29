// D4324, QoI: without -fcontract-variant-mangling, non-default contract
// options rename nothing (d4324-contract-variant-symbols.C has it), and an
// explicit instantiation declaration still suppresses implicit
// instantiation.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-evaluation-semantic=observe -O1" }

[[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
[[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
struct B { virtual int v (int x) { contract_assert (x > 0); return x; } virtual ~B () = default; };
template<class T> int fm (T t) { contract_assert (t > 0); return t; }
extern template int fm<int> (int);
int use (int x) { B b; return f (x) + g (x) + b.v (x) + fm (x); }

// { dg-final { scan-assembler {_Z1fi:} } }
// { dg-final { scan-assembler {_Z1gi:} } }
// { dg-final { scan-assembler-not {\.contract_} } }
// { dg-final { scan-assembler-not {_Z2fmIiEiT_:} } }
