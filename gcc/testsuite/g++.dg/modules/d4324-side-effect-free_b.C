// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
import side_effect_free;

int a (int x) side_effect_free { return sef (x) + sef_inl (x); }
int b (int x) side_effect_free { return plain (x); }	// { dg-error "call to 'int plain@side_effect_free\\(int\\)', which is not declared 'side_effect_free' or 'conveyor'" }
struct D : B { int v (int x) override { return x; } };	// { dg-error "overriding 'side_effect_free' virtual function" }
