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

// Default member initializers and default arguments keep what they
// violate: a rule against UB only, or one against side effects.
export struct Bb { int i; };
export struct Dd : Bb { int j; };
export struct U { Dd *d = static_cast<Dd *> ((Bb *) nullptr); };
export struct S { int *p = new int; };
export int ud (Dd *d = static_cast<Dd *> ((Bb *) nullptr)) side_effect_free;
export int sd (int *p = new int) side_effect_free;

// A side_effect_free(auto) template keeps its '(auto)': an importer
// deduces each specialization.
export template<typename T>
int ta (const T &x) side_effect_free(auto) { return x.get (); }
