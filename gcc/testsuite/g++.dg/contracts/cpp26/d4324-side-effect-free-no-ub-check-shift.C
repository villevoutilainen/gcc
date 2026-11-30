// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a constant shift count out of range compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -Wno-shift-count-overflow" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
int f (int a) side_effect_free { return a << 40; }

int main () { return 0; }
