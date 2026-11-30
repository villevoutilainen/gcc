// D4324: with client-side checks off (the default for non-virtual
// functions), a conveyor caller makes no check of its callee's
// ordinary precondition, and with definition-side checks off the
// conveyor function's own definition makes none either.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontracts-definition-check=off" }
#include <contracts>

int d (int x) conveyor pre (x > 0) post (r: r > 0) { return x; }
int conv (int x) conveyor { return d (x); }
