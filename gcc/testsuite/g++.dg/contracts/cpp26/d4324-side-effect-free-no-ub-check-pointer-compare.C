// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a relational comparison of pointers compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
bool f (int *a, int *b) side_effect_free { return a < b; }

int main () { int i[2] {}; return !f (&i[0], &i[1]); }
