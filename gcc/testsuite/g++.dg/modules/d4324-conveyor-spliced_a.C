// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
// P4423: a default member initializer or a default argument that violates
// the conveyor rules is found so when it is built, in the module's TU; an
// importer's conveyor function that uses it is an error, as in a TU that
// declares them itself.
module;
#include <contracts>
export module conveyor_spliced;
// { dg-module-cmi conveyor_spliced }

export struct P { P (int *) { } };		// not conveyor
export struct A { P p = nullptr; };		// aggregate; the initializer isn't conveyor
export struct Ok { int i = 1; Ok () = default; };
export int nc ();
export inline int g (int x = nc ()) conveyor { return x; }
export struct S { int m (int x = nc ()) conveyor { return x; } };
