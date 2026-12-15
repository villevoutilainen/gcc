// D4324: CCO require_uniform_semantics emits a strong (.globl) guard symbol
// in a hash-keyed COMDAT group for ODR-used vague-linkage functions even when
// fully inlined at -O2 or ignored.  Unused inline functions, strong
// definitions, and non-opting CCOs emit no guard.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-evaluation-semantic=ignore -O2" }

#include <contracts>

struct uniform_ctrl : std::contracts::default_control {
  static constexpr bool
  require_uniform_semantics(std::contracts::assertion_static_info) noexcept
  { return true; }
};
inline constexpr uniform_ctrl uniform_v{};

inline int unused_fn (int x) pre<std::contracts::mandatory_v> (x > 0) { return x; }
inline int plain_fn (int x) pre (x > 0) { return x + 1; }
inline int mandatory_fn (int x) pre<std::contracts::mandatory_v> (x > 0) { return x + 2; }
inline int uniform_ignored_fn (int x) pre<uniform_v> (x > 0) { return x + 3; }
inline int assert_fn (int x) { contract_assert<std::contracts::mandatory_v> (x > 0); return x + 4; }
template<class T> T tmpl_fn (T x) pre<std::contracts::mandatory_v> (x > 0) { return x + 5; }
int strong_fn (int x) pre<std::contracts::mandatory_v> (x > 0) { return x + 6; }

int
caller (int x)
{
  return plain_fn (x) + mandatory_fn (x) + uniform_ignored_fn (x)
	 + assert_fn (x) + tmpl_fn (x) + strong_fn (x);
}

// { dg-final { scan-assembler {\.globl\t_Z12mandatory_fni\.__contract_guard} } }
// { dg-final { scan-assembler {\.section\t\.rodata\._Z12mandatory_fni\.__contract_guard,"aG",@progbits,_Z12mandatory_fni\.__contract_guard\.[0-9a-f]{16},comdat} } }
// { dg-final { scan-assembler {\.globl\t_Z18uniform_ignored_fni\.__contract_guard} } }
// { dg-final { scan-assembler {\.globl\t_Z9assert_fni\.__contract_guard} } }
// { dg-final { scan-assembler {\.globl\t_Z7tmpl_fnIiET_S0_\.__contract_guard} } }
// { dg-final { scan-assembler-not {\.weak\t[^\n]*__contract_guard} } }
// { dg-final { scan-assembler-not {_Z9unused_fni\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z8plain_fni\.__contract_guard} } }
// { dg-final { scan-assembler-not {_Z9strong_fni\.__contract_guard} } }
