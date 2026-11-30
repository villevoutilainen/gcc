// D4324: side_effect_free keeps every conveyor rule against side effects.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

int g;
const int cg = 1;
thread_local int tl;
struct S { int i; ~S (); };
struct M { mutable int m; int *p; };

int v1 () side_effect_free { return g; } // { dg-error "use of non-const variable 'g' with static storage duration not permitted in a side_effect_free function or predicate" }
int v2 () side_effect_free { return cg; }
int v3 () side_effect_free { return tl; } // { dg-error "use of 'thread_local' variable 'tl' not permitted in a side_effect_free function or predicate" }
void t1 () side_effect_free { throw 1; } // { dg-error "'throw'-expression not permitted in a side_effect_free function or predicate" }
int *n1 () side_effect_free { return new int; } // { dg-error "'new'-expression not permitted in a side_effect_free function or predicate" }
void d1 (int *p) side_effect_free { delete p; } // { dg-error "'delete'-expression not permitted in a side_effect_free function or predicate" }
void x1 (S *s) side_effect_free { s->~S (); } // { dg-error "explicit destructor call not permitted in a side_effect_free function or predicate" }
using I = int;
void x2 (int *p) side_effect_free { p->~I (); } // { dg-error "pseudo-destructor call not permitted in a side_effect_free function or predicate" }
void w1 (const M &c) side_effect_free { c.m = 1; } // { dg-error "write to mutable member 'M::m' of a const object that did not begin its lifetime in this side_effect_free function" }
void w2 (const M &c) side_effect_free { *c.p = 1; } // { dg-error "write through pointer member 'M::p' of a const object" }
void w3 (const int *p) side_effect_free { *const_cast<int *> (p) = 1; } // { dg-error "cast removes 'const' from 'p', which did not begin its lifetime in this side_effect_free function" }

// What the function owns, it may write.
int ok1 (int x) side_effect_free { const M m { 1, nullptr }; m.m = x; return m.m; }
