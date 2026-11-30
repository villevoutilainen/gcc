// D4324: an override of a side_effect_free virtual function is
// side_effect_free or conveyor; one of a conveyor virtual is conveyor.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>

struct B
{
  virtual int s (int x) side_effect_free { return x; } // { dg-message "overridden function" }
  virtual int c (int x) conveyor { return x; } // { dg-message "overridden function" }
};

struct D1 : B
{
  int s (int x) side_effect_free override { return x; }
  int c (int x) conveyor override { return x; }
};
struct D2 : B { int s (int x) conveyor override { return x; } };
struct D3 : B { int s (int x) override { return x; } }; // { dg-error "overriding 'side_effect_free' virtual function must itself be declared 'side_effect_free' or 'conveyor'" }
struct D4 : B { int c (int x) side_effect_free override { return x; } }; // { dg-error "overriding 'conveyor' virtual function must itself be declared 'conveyor'" }

// A virtual call through the base trusts the override.
int v (B &b, int x) side_effect_free { return b.s (x); }
