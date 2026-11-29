// { dg-additional-options "-fmodules -fcontracts -O1" }
// { dg-require-effective-target c++26 }
// D4324, QoI: a module built with the default contract options (and
// without -fcontract-variant-mangling): in an importer with other options
// and the flag, its contract-dependent definitions get the default
// options' suffix, since their code was compiled with those.
export module N;
// { dg-module-cmi N }

export [[gnu::noinline]] inline int f2 (int x) { contract_assert (x > 0); return x; }
