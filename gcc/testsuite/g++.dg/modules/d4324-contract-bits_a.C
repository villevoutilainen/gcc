// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
// D4324/P4423/P4425: a function declared 'conveyor' or 'symbolic' keeps
// being so in an importer: the declaration's flags travel with it.
module;
#include <contracts>
export module contract_bits;
// { dg-module-cmi contract_bits }

export inline int same (int x) conveyor { return x; }
export int sym (int x) symbolic;
