// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a local variable with no initializer compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
int f (int a) side_effect_free
{
  int x;
  x = a;
  return x;
}

int main () { return f (0); }
