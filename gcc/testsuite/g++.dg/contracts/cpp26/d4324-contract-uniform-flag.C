// D4324: -fcontract-uniform-check emits strong hash-keyed COMDAT guards for
// bare P2900 contracts without -fcontract-control-objects.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-uniform-check -O2" }

inline int f (int x) pre (x > 0) { return x; }
inline int g (int x) { contract_assert (x > 0); return x + 1; }
inline int no_contract (int x) { return x + 2; }

int
use (int x)
{
  return f (x) + g (x) + no_contract (x);
}

// { dg-final { scan-assembler {\.globl\t_Z1fi\.__contract_guard} } }
// { dg-final { scan-assembler {\.section\t\.rodata\._Z1fi\.__contract_guard,"aG",@progbits,_Z1fi\.__contract_guard\.[0-9a-f]{16},comdat} } }
// { dg-final { scan-assembler {\.globl\t_Z1gi\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z11no_contracti\.__contract_guard} } }
