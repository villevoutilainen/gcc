// D4324: whether a contract check is part of a conveyor function's code
// depends on the side it is checked on.  With definition-side checks
// off, a conveyor function's ordinary precondition is checked only by
// its callers; a caller-side check made by a conveyor caller is part of
// that caller's code and must be a conveyor check, ignored or not, while
// one made by an ordinary caller can be anything.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects -fcontracts-client-check=pre -fcontracts-definition-check=off" }
#include <contracts>
namespace sc = std::contracts;

int d (int x) conveyor pre (x > 0) { return x; }
int h (int x) conveyor pre<sc::controls::ignore_v> (x > 0);
int k (int x) conveyor pre<sc::conveyor_assert_v> (x > 0);

int conv1 (int x) conveyor { return d (x); } // { dg-error "precondition of 'int d\\(int\\)' is checked by its caller, a conveyor function or predicate, but does not have a conveyor control object" }
int conv2 (int x) conveyor { return h (x); } // { dg-error "precondition of 'int h\\(int\\)' is checked by its caller" }
int conv3 (int x) conveyor { return k (x); }
int ord (int x) { return d (x) + h (x); }
