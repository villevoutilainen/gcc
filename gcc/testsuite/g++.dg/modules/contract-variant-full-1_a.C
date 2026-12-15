// { dg-additional-options "-fmodules -fcontracts -fcontract-variant-mangling=full -fcontract-evaluation-semantic=observe -O1" }
// { dg-require-effective-target c++26 }
// D4324: -fcontract-variant-mangling=full across a C++20 module boundary.
export module M_vfull;
// { dg-module-cmi M_vfull }

export [[gnu::noinline]] inline int
f (int x) pre (x > 0)
{
  contract_assert (x < 100);
  return x;
}

export [[gnu::noinline]] inline int
g (int x)
{
  return f (x) + 1;
}
