// D4324: an implicit (or explicitly defaulted) special member is
// side_effect_free if every corresponding base/member special member is
// side_effect_free or conveyor, as it is conveyor if every one is
// conveyor.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <contracts>

struct Sef
{
  int v = 0;
  Sef () side_effect_free { }
  Sef (const Sef &o) side_effect_free : v (o.v) { }
  ~Sef () side_effect_free { }
};
struct Plain { Plain (); Plain (const Plain &); };

struct HasSef { Sef s; };		// implicit members side_effect_free
struct HasPlain { Plain p; };

int u1 () side_effect_free { HasSef h; HasSef c = h; return c.s.v; }
int u2 () side_effect_free { HasPlain h; return 0; } // { dg-error "call to 'HasPlain::HasPlain\\(\\)', which is not declared 'side_effect_free' or 'conveyor'" }
int c1 (const HasSef &h) conveyor { HasSef c = h; return 0; } // { dg-error "call to 'HasSef::HasSef\\(const HasSef&\\)', which is not declared 'conveyor'" }

// A default member initializer that breaks only a UB rule leaves the
// default constructor side_effect_free, not conveyor.
struct B { int i; };
struct D : B { int j; };
struct Ub { D *d = static_cast<D *> ((B *) nullptr); };
int u3 () side_effect_free { Ub u; return u.d != nullptr; }

// Explicitly defaulted.
struct Def { Sef s; Def () = default; Def (const Def &) = default; };
int u4 () side_effect_free { Def d; Def e = d; return e.s.v; }
struct Bad { Plain p; Bad () side_effect_free = default; }; // { dg-error "cannot be declared 'side_effect_free' because the implicit declaration is neither 'side_effect_free' nor 'conveyor'" }
