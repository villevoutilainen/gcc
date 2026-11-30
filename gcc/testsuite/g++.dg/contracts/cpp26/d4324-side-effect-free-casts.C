// D4324: a side_effect_free function may reinterpret_cast between
// pointers, but not from an integer to a pointer, which forges access to
// state nobody passed in.  Narrowing is allowed.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

#include <cstdint>

const char *p1 (const int *p) side_effect_free { return reinterpret_cast<const char *> (p); }
std::uintptr_t p2 (const int *p) side_effect_free { return reinterpret_cast<std::uintptr_t> (p); }
int *p3 (std::uintptr_t a) side_effect_free { return reinterpret_cast<int *> (a); } // { dg-error "'reinterpret_cast' from integer type 'uintptr_t' \\{aka '\[^'\]*'\\} to pointer type 'int\\*' not permitted in a side_effect_free function or predicate" }
int p4 (const int *p) side_effect_free { return *reinterpret_cast<int *> (reinterpret_cast<std::uintptr_t> (p)); } // { dg-error "'reinterpret_cast' from integer type" }

template<typename T>
T *p5 (T a) side_effect_free { return reinterpret_cast<T *> (a); } // { dg-error "'reinterpret_cast' from integer type 'long int' to pointer type 'long int\\*'" }
int **p5i () { return p5 (static_cast<int *> (nullptr)); }
long *p5l () { return p5 (1L); }

char n1 (int x) side_effect_free { char c { static_cast<char> (x) }; return c; }
int n2 (long x) side_effect_free { int i = x; return i; }
