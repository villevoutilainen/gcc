// { dg-module-do run }
// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
// P4426: contracts on function pointer declarations travel through a
// module: on a variable, a member, a member of a class template, and a
// local of an exported inline function (whose synthesized check function
// the importer defines for itself), including a postcondition that binds
// the result.
module;
#include <contracts>
export module fnptr_contracts;
// { dg-module-cmi fnptr_contracts }

namespace sc = std::contracts;
export inline int violations;
export struct count {
  static constexpr bool is_ignored (sc::assertion_static_info) { return false; }
  static constexpr bool constify (sc::assertion_static_info) { return false; }
  static constexpr bool assumable (sc::assertion_static_info) { return false; }
  void operator() (const sc::assertion_context& ctx) const
  { if (!ctx.check ()) ++violations; }
};
export inline constexpr count count_v{};
export inline void f (int) {}
export inline int twice (int x) { return 2 * x; }
export inline void (*p) (int a) pre<count_v>(a > 0) = f;
export struct S { void (*fp) (int a) pre<count_v>(a > 0) = f; };
export template<class T> struct H { void (*fp) (T a) pre<count_v>(a > 0) = f; };
export inline int via_local (int x)
{
  int (*lp) (int a) pre<count_v>(a > 0) post<count_v>(r: r < 10) = twice;
  return lp (x);
}
