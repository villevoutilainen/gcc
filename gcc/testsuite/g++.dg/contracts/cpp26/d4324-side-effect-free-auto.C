// D4324: 'side_effect_free(auto)': a template's side_effect_free-ness is
// deduced per specialization from whether its body keeps the
// side_effect_free rules -- the rules against side effects only.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

int g;
struct B { int i; };
struct D : B { int j; };

struct Pure { int get () const side_effect_free { return 1; } };
struct Impure { int get () const { return g; } };
struct Downcast { int get () const side_effect_free { return static_cast<const D *> ((const B *) this) != nullptr; } };

template<typename T>
int t (const T &x) side_effect_free(auto) { return x.get (); }

int a1 () side_effect_free { return t (Pure {}); }
int a2 () side_effect_free { return t (Downcast {}); }	// a UB rule only: still side_effect_free
int a3 () side_effect_free { return t (Impure {}); }	// { dg-error "call to 'int t\\(const T&\\) \\\[with T = Impure\\\]', which is not declared 'side_effect_free' or 'conveyor'" }
int a4 () { return t (Impure {}); }			// an ordinary caller: fine

// A conveyor caller wants conveyor: side_effect_free(auto) never deduces
// that.
int c1 () conveyor { return t (Pure {}); }		// { dg-error "which is not declared 'conveyor'" }
// { dg-message "carries no guarantee" "" { target *-*-* } 16 }

// Redeclarations agree on the '(auto)'.
template<typename T> int r (T) side_effect_free(auto);	// { dg-message "previous declaration" }
template<typename T> int r (T) side_effect_free;	// { dg-error "differs in 'side_effect_free\\(auto\\)'" }

// An explicit instantiation's 'side_effect_free' asserts the deduction.
template<typename T> int e (T x) side_effect_free(auto) { return x.get (); } // { dg-message "template declared here" }
template int e (Pure) side_effect_free;
template int e (Impure) side_effect_free;		// { dg-error "'side_effect_free' specified in explicit instantiation does not match" }

// Both '(auto)' forms together, like both specifiers, are an error.
template<typename T> int both (T) conveyor(auto) side_effect_free(auto); // { dg-error "'conveyor' implies 'side_effect_free'" }
