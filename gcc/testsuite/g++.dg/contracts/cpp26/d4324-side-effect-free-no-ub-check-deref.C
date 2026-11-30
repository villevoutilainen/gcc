// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a dereference with no proof the pointer is valid compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
int f (int *p) side_effect_free { return *p; }

int main () { int i = 0; return f (&i); }
