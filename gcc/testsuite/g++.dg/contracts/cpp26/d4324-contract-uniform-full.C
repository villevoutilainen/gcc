// D4324: -fcontract-uniform-check=full also emits a sentinel COMDAT guard for
// contract-free ODR-used vague-linkage functions, while unused inline
// functions and always_inline functions (like std::move/std::forward) emit
// no guard, and non-PIC builds emit no .init_array check.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-uniform-check=full -fno-PIC -fno-PIE -O2" }

inline int f (int x) pre (x > 0) { return x; }
inline int no_contract (int x) { return x + 2; }
inline int unused_no_contract (int x) { return x + 3; }
[[gnu::always_inline]] inline int ai_plain (int x) { return x + 4; }
[[gnu::always_inline]] inline int ai_contract (int x) pre (x > 0) { return x + 5; }

int
use (int x)
{
  return f (x) + no_contract (x) + ai_plain (x) + ai_contract (x);
}

// { dg-final { scan-assembler {\.globl\t_Z1fi\.__contract_guard} } }
// { dg-final { scan-assembler {\.globl\t_Z11no_contracti\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z18unused_no_contracti\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z8ai_plaini\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z11ai_contracti\.__contract_guard} } }
// { dg-final { scan-assembler-not {\.section\t\.init_array} } }
