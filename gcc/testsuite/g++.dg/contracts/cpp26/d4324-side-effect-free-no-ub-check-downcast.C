// D4324: side_effect_free has conveyor's side-effect rules but none of its
// UB-avoidance checks, so a static_cast from base to derived compiles clean in a side_effect_free
// function, where conveyor rejects it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-excess-errors "side_effect_free is not implemented yet" }
struct B { int i; };
struct D : B { int j; };

D *f (B *b) side_effect_free { return static_cast<D *> (b); }

int main () { D d {}; return f (&d) != &d; }
