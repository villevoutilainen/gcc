// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a reference parameter without <contracts> included (no is_object_address precondition is synthesized) compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
int f (const int &r) side_effect_free { return r; }

int main () { int i = 0; return f (i); }
