// { dg-module-do run }
// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects -fcontract-evaluation-semantic=observe" }
// { dg-require-effective-target c++26 }
// P4427: an override in one module inherits a base's contracts from
// another (inherited ()), or names them (base_contract<Base> ()); an
// importer calls it.  A module writes an inherited contract pending, naming
// the base contract by its index among the base function's, and an
// importer resolves it against its own predicate function.
module;
#include <contracts>
export module inherited_base;
// { dg-module-cmi inherited_base }

namespace sc = std::contracts;
export struct inheriting : sc::default_control {
  static constexpr bool inherited (sc::assertion_static_info) noexcept { return true; }
};
export inline constexpr inheriting inheriting_v;
export struct Base {
  virtual int g (const int x) pre<inheriting_v>(x != 1) post<inheriting_v>(r: r != 2)
  { return x; }
  virtual ~Base () = default;
};
