// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
import side_effect_free;

int a (int x) side_effect_free { return sef (x) + sef_inl (x); }
int b (int x) side_effect_free { return plain (x); }	// { dg-error "call to 'int plain@side_effect_free\\(int\\)', which is not declared 'side_effect_free' or 'conveyor'" }
struct D : B { int v (int x) override { return x; } };	// { dg-error "overriding 'side_effect_free' virtual function" }

int u1 () side_effect_free { U u {}; return ud (); }
int u2 () side_effect_free { S s {}; return 0; }	// { dg-error "default member initializer for 'S@side_effect_free::p', which violates the 'side_effect_free' rules" }
int u3 () side_effect_free { return sd (); }	// { dg-error "default argument for 'p' of 'int sd@side_effect_free\\(int\\*\\)', which violates the 'side_effect_free' rules" }
int u4 () conveyor { U u {}; return 0; }	// { dg-error "default member initializer for 'U@side_effect_free::d', which violates the 'conveyor' rules" }

int gv;
struct P { int get () const side_effect_free { return 1; } };
struct I { int get () const { return gv; } };
int t1 () side_effect_free { return ta (P {}); }
int t2 () side_effect_free { return ta (I {}); }	// { dg-error "call to 'int ta@side_effect_free\\(const T&\\) \\\[with T = I\\\]', which is not declared 'side_effect_free' or 'conveyor'" }
