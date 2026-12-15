// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects -O2" }
// { dg-require-effective-target c++26 }
import contract_uniform_mod;

int
use_mod (int x)
{
  return mf (x);
}
