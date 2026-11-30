// { dg-options "-std=c++26 -fcontracts -fcontract-control-objects" }
// D4324: a function declared side_effect_free in a PCH stays so.
int sef (int x) side_effect_free;
int plain (int x);
