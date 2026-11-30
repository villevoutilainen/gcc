// D4324/P4427: a conveyor override with no contracts of its own inherits
// its base's inherited() contracts like any other override.  The
// implicit preconditions synthesized for its own 'this' and reference
// parameters aren't contracts of its own and don't stop it, and the
// base's synthesized ones aren't inherited (nor do they take part in
// the base's inherited() agreement).
// { dg-do run { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
#include <contracts>
namespace sc = std::contracts;

int violations;
struct rep {
  static constexpr bool is_ignored (sc::assertion_static_info) { return false; }
  void operator() (const sc::assertion_context& ctx) const
  { if (!ctx.check ()) ++violations; }
};
struct inh : rep {
  static constexpr bool inherited (sc::assertion_static_info) { return true; }
  static constexpr bool is_conveyor (sc::assertion_static_info) { return true; }
};

struct B { virtual int w (int x) pre<inh{}> (x > 0) { return x; } };
struct D : B { int w (int x) conveyor override { return x; } };
struct E : B { int w (int x) override { return x; } };

int main ()
{
  D d;
  d.w (-1);			// checked by the caller and in D::w
  if (violations != 2)
    __builtin_abort ();
  E e;
  e.w (-1);
  if (violations != 4)
    __builtin_abort ();
}
