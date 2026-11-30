// { dg-options "-std=c++26 -fcontracts -fcontract-control-objects" }
#include "d4324-side-effect-free-1.H"

int a (int x) side_effect_free { return sef (x); }
int b (int x) side_effect_free { return plain (x); } // { dg-error "call to 'int plain\\(int\\)', which is not declared 'side_effect_free' or 'conveyor'" }
