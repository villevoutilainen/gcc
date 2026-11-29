// { dg-options "-std=c++26 -fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore" }
// D4324, QoI: f's dependence on the contract options (its contract_assert)
// is noted on f, and travels with it in the precompiled header: under
// ignore, nothing of the assertion is left in the lowered body.
[[gnu::noinline]] inline int f (int x) { contract_assert (x > 0); return x; }
