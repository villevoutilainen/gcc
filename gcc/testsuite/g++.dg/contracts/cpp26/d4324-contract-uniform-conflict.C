// D4324: -fcontract-uniform-check and -fcontract-variant-mangling are
// mutually exclusive policies and diagnose an error when combined.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-uniform-check -fcontract-variant-mangling" }
// { dg-error "cannot be used together" "" { target *-*-* } 0 }

inline int f (int x) pre (x > 0) { return x; }
int use (int x) { return f (x); }
