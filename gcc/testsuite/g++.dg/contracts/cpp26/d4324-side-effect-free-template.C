// D4324: a side_effect_free template is checked per instantiation; an
// explicit instantiation's 'side_effect_free' must match.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

int plain (int x);

template<typename T>
int t (T x) side_effect_free { return x.get (); } // { dg-error "call to 'int Bad::get\\(\\) const', which is not declared 'side_effect_free' or 'conveyor'" }

struct Good { int get () const side_effect_free { return 1; } };
struct Bad { int get () const { return 2; } };

int a = t (Good {});
int b = t (Bad {});

template<typename T> int e (T x) { return 0; } // { dg-message "template declared here" }
template int e (int) side_effect_free; // { dg-error "'side_effect_free' specified in explicit instantiation does not match the instantiated declaration" }
template<typename T> int e2 (T x) side_effect_free { return 0; }
template int e2 (int) side_effect_free;
