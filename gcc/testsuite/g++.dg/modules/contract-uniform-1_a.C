// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects -O2" }
// { dg-require-effective-target c++26 }
// D4324: uniform COMDAT guard works across C++20 modules for inline
// functions carrying mandatory_v pre and contract_assert.
module;
#include <contracts>
export module contract_uniform_mod;
// { dg-module-cmi contract_uniform_mod }

export inline int
mf (int x)
  pre<std::contracts::mandatory_v> (x > 0)
{
  contract_assert<std::contracts::mandatory_v> (x < 100);
  return x + 1;
}
