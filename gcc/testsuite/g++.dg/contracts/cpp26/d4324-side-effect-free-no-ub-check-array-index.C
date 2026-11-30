// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so an array index with no proof it is in bounds compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
int f (int i) side_effect_free
{
  int arr[3] = {1, 2, 3};
  return arr[i];
}

int main () { return f (1) - 2; }
