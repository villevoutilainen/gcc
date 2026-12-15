// D4324: -fcontract-variant-mangling=full gives each contract-dependent
// vague-linkage function (and COMDAT vtable) a per-function transitive Merkle
// hash suffix, handles mutually recursive cycles deterministically via SCC,
// and leaves contract-independent functions and strong definitions untouched.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling=full -fcontract-evaluation-semantic=observe -O1" }

[[gnu::noinline]] inline int counter () { static int n; return ++n; }
[[gnu::noinline]] inline int f1 (int x) pre (x > 0) { counter (); return x; }
[[gnu::noinline]] inline int f2 (int x) pre (x > 1) { return x; }
[[gnu::noinline]] inline int g1 (int x) { return f1 (x) + 1; }
template<class T> [[gnu::noinline]] T rec_b (T x);
template<class T> [[gnu::noinline]] T rec_a (T x) pre (x >= 0) { return x ? rec_b (x - 1) : 0; }
template<class T> [[gnu::noinline]] T rec_b (T x) { return x ? rec_a (x - 1) : 1; }
struct B {
  virtual int v (int x) { contract_assert (x > 0); return x; }
  virtual ~B () = default;
};
[[gnu::noinline]] inline int callv (B &b, int x) { return b.v (x); }
int strong (int x) pre (x > 0) { return x; }

int
use (int x)
{
  B b;
  return f1 (x) + f2 (x) + g1 (x) + rec_a (x) + callv (b, x) + strong (x);
}

// { dg-final { scan-assembler {_Z2f1i\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z2f2i\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z2g1i\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z5rec_aIiET_S0_\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z5rec_bIiET_S0_\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZN1B1vEi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_ZTV1B\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler {_Z7counterv:} } }
// { dg-final { scan-assembler {_Z6strongi:} } }
// { dg-final { scan-assembler-not {_Z7counterv\.contract_} } }
// { dg-final { scan-assembler-not {_Z6strongi\.contract_} } }
// { dg-final { scan-assembler-not {__contract_guard} } }
