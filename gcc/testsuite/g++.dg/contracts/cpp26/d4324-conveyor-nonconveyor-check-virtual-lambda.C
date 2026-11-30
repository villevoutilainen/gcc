// D4324: a virtual function's contracts are always checked by its
// callers, so a conveyor caller of a conveyor virtual function with an
// ordinary precondition makes a non-conveyor check; and a conveyor
// lambda's body is a conveyor function's body.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontracts-definition-check=off" }
#include <contracts>
namespace sc = std::contracts;

struct B { virtual int v (int x) conveyor pre (x > 0); };
int vc (B& b, int x) conveyor pre<sc::conveyor_assert_v> (std::is_object_address (&b))
{ return b.v (x); } // { dg-error "precondition of 'virtual int B::v\\(int\\)' is checked by its caller" }

auto lam = [] (int x) conveyor { contract_assert (x > 0); return x; }; // { dg-error "'contract_assert' in conveyor function" }
