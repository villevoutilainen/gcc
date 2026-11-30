// D4324: a conveyor override that inherits an ordinary precondition
// checks it in its definition, so it is rejected like one of its own.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
#include <contracts>
namespace sc = std::contracts;

struct inh {
  static constexpr bool is_ignored (sc::assertion_static_info) { return false; }
  static constexpr bool inherited (sc::assertion_static_info) { return true; }
  void operator() (const sc::assertion_context& ctx) const
  { if (!ctx.check ()) __builtin_trap (); }
};

struct B { virtual int w (int x) pre<inh{}> (x > 0) { return x; } }; // { dg-error "precondition of conveyor function 'virtual int D::w\\(int\\)' is checked in its definition" }
struct D : B { int w (int x) conveyor override { return x; } };
