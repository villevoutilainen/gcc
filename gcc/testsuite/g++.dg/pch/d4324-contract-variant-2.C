// { dg-options "-std=c++26 -fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=ignore" }
#include "d4324-contract-variant-2.H"

// The precompiled header was built with the same options, and is used:
// f is a variant either way, so the assembly is the same.
int use (int x) { return f (x); }
