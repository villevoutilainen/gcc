// { dg-additional-options "-fmodules -fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O1" }
// { dg-require-effective-target c++26 }
// D4324, QoI: with -fcontract-variant-mangling, a module records the
// contract options its definitions were compiled with (here observe), and
// an importer names the variants among those definitions by them, whatever
// its own options: the code is the module's.  f's dependence on the
// options (its contract_assert) is noted on f and streamed with it.
export module M;
// { dg-module-cmi M }

export [[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
export [[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
export template<class T> [[gnu::noinline]] T t (T x) { contract_assert (x > 0); return x; }
