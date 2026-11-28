// D4324: the object an assertion names is constexpr, so const, and its
// operator() is called on it as on any const object: a non-const
// operator() isn't viable, in either form.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

#include <contracts>

namespace sc = std::contracts;

struct base
{
  static constexpr bool is_ignored (sc::assertion_static_info) noexcept { return false; }
  static constexpr bool constify (sc::assertion_static_info) noexcept { return false; }
};

struct nonconst : base
{
  void operator() (const sc::assertion_context&);
};
inline constexpr nonconst nonconst_v {};

// A non-const operand form isn't viable either: the context-only form,
// which is const, is called.
struct nonconst_operands : base
{
  void operator() (const sc::assertion_context&) const;
  void operator() (const sc::assertion_context&, const int&);
};
inline constexpr nonconst_operands nonconst_operands_v {};

// The call is formed where the check is, in the definition.
int f (int x) pre<nonconst_v> (x > 0) { return x; }	// { dg-error "discards qualifiers" }
int g (int x) pre<nonconst_operands_v> (x > 0) { return x; }
