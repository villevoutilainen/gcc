// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects -fcontract-evaluation-semantic=observe" }
// { dg-require-effective-target c++26 }
module;
#include <contracts>
export module inherited_mid;
// { dg-module-cmi inherited_mid }
import inherited_base;

export struct Mid : Base { int g (const int x) override { return x; } };	// inherits both
export struct Mid2 : Base {
  int g (const int x) override pre (std::contracts::base_contract<Base> () && x != 5)
  { return x; }
};
