// { dg-additional-options "-fmodules -fcontracts -fcontract-control-objects" }
// { dg-require-effective-target c++26 }
// D4324: an imported function keeps its 'side_effect_free' (or its
// absence), for calls, redeclarations and overrides in the importer.
export module side_effect_free;
// { dg-module-cmi side_effect_free }

export int sef (int x) side_effect_free;
export inline int sef_inl (int x) side_effect_free { return x; }
export int plain (int x);
export struct B { virtual int v (int x) side_effect_free { return x; } };
