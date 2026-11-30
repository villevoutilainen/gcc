// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so std::unreachable compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
#include <utility>

int f (int a) side_effect_free
{
  if (a)
    return 1;
  std::unreachable ();
}

int main () { return f (1) - 1; }
