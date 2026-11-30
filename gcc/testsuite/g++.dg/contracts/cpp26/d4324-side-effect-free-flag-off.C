// D4324: without -fcontract-control-objects, side_effect_free is no
// specifier.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts" }

int f (int x) side_effect_free; // { dg-error "expected" }
int side_effect_free (int x) { return x; }
