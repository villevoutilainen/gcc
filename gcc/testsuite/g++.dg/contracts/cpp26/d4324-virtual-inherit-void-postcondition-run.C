// D4324/P4427: a postcondition of a void virtual function, inherited by an
// override (inherited ()) or named by base_contract<Base> () in the
// override's own postcondition, is checked through the base's predicate
// function, which takes no result parameter for a void function.  Passing
// one anyway crashed the compiler (estimate_move_cost, tree-inline.cc).
// { dg-do run { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontract-evaluation-semantic=observe" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }

#include <contracts>
#include <cstdlib>

struct inheriting : std::contracts::default_control
{
  static constexpr bool inherited (std::contracts::assertion_static_info) noexcept
  { return true; }
};
inline constexpr inheriting inheriting_v;

int violations;

void
handle_contract_violation (const std::contracts::contract_violation &)
{
  ++violations;
}

struct Base
{
  virtual void f (const int x) post<inheriting_v> (x != 2);
  virtual void g (const int x) post (x != 2);
};
void Base::f (const int) {}
void Base::g (const int) {}

struct Derived : Base
{
  void f (const int x) override;	// inherits Base::f's postcondition
  void g (const int x) override post (std::contracts::base_contract<Base> ());
};
void Derived::f (const int) {}
void Derived::g (const int) {}

int
main ()
{
  Derived d;
  d.f (0);
  d.g (0);
  if (violations != 0)
    std::abort ();
  d.f (2);	// the inherited postcondition: checked by the caller and
		// in the definition
  if (violations == 0)
    std::abort ();
  int after_f = violations;
  d.g (2);	// base_contract<Base> () in Derived::g's postcondition
  if (violations == after_f)
    std::abort ();
}
