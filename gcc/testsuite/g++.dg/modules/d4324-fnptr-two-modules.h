#include <contracts>
namespace sc = std::contracts;
inline int violations;
struct count {
  static constexpr bool is_ignored (sc::assertion_static_info) { return false; }
  static constexpr bool constify (sc::assertion_static_info) { return false; }
  static constexpr bool assumable (sc::assertion_static_info) { return false; }
  void operator() (const sc::assertion_context& ctx) const
  { if (!ctx.check ()) ++violations; }
};
inline constexpr count count_v{};
inline int twice (int x) { return 2 * x; }
