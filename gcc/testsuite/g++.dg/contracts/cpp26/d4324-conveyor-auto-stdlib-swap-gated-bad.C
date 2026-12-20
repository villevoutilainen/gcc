// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

#include <utility>

bool
gated_without_macro (int a, int b) conveyor
{
  if (a > b)
    std::swap (a, b); // { dg-error "not declared .conveyor." }
  return a <= b;
}
