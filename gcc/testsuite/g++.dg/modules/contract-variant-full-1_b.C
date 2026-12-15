// { dg-additional-options "-fmodules -fcontracts -fcontract-variant-mangling=full -fcontract-evaluation-semantic=observe -O1" }
// { dg-require-effective-target c++26 }
import M_vfull;

int
use (int x)
{
  return g (x);
}
