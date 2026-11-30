// D4324: the side_effect_free specifier: a context-sensitive identifier,
// written where 'conveyor' is, and not together with it.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }

int side_effect_free = 1;
int f (int side_effect_free) side_effect_free { return side_effect_free; }

int g1 (int x) side_effect_free conveyor; // { dg-error "'conveyor' implies 'side_effect_free'; they cannot both be specified" }
int g2 (int x) conveyor side_effect_free; // { dg-error "'conveyor' implies 'side_effect_free'" }

template<typename T>
int h (T x) side_effect_free(auto); // { dg-error "'side_effect_free\\(auto\\)' is not supported yet" }

int r1 (int x) side_effect_free; // { dg-message "previous declaration" }
int r1 (int x); // { dg-error "redeclaration 'int r1\\(int\\)' differs in 'side_effect_free' from previous declaration" }
int r2 (int x); // { dg-message "previous declaration" }
int r2 (int x) side_effect_free; // { dg-error "differs in 'side_effect_free'" }
int r3 (int x) side_effect_free; // { dg-message "previous declaration" }
int r3 (int x) conveyor; // { dg-error "differs in 'conveyor'" }
int r4 (int x) side_effect_free;
int r4 (int x) side_effect_free { return x; }

// An explicit specialization is a function of its own.
template<typename T> int s (T x) side_effect_free { return 0; }
template<> int s (int x) { return x; }
template<> int s (long x) conveyor { return 0; }

// Lambdas.
int l (int x) side_effect_free
{
  auto a = [] (int y) side_effect_free { return y; };
  return a (x) + [&] () { return x; } ();
}

// constexpr.
constexpr int c (int x) side_effect_free { return x + 1; }
static_assert (c (1) == 2);

// GNU __attribute__((pure)) is unrelated: it makes no function
// side_effect_free, and side_effect_free doesn't imply it.
__attribute__((pure)) int gp (int x);
int u (int x) side_effect_free { return gp (x); } // { dg-error "call to 'int gp\\(int\\)', which is not declared 'side_effect_free' or 'conveyor'" }
__attribute__((pure)) int both (int x) side_effect_free;
int u2 (int x) side_effect_free { return both (x); }
