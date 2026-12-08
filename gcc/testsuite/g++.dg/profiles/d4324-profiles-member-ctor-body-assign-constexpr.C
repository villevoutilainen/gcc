// P4222 Initialization profile, S5.1: constexpr and implicitly-constexpr
// constructors are deferred to EOF drain and checked just like ordinary
// constructors (a constexpr constructor need not initialize members on
// runtime paths in C++20+).
// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];

extern void use (int *);

struct ConstexprEmpty {
  int *p;
  constexpr ConstexprEmpty () {}	// { dg-error "does not initialize member" }
};

struct ConstexprOneBranch {
  int *p;
  constexpr ConstexprOneBranch (bool b) { if (b) p = nullptr; }	// { dg-error "does not initialize member" }
};

struct DefaultedWithNsdmi {
  int *p;
  int q = 0;
  DefaultedWithNsdmi () = default;	// { dg-error "does not initialize member" }
};

struct ImplicitWithNsdmi {	// { dg-error "does not initialize member" }
  int *p;
  int q = 0;
};

struct ConstexprExposeThis {
  int *p;
  constexpr int *helper () const { return p; }
  constexpr ConstexprExposeThis ()	// { dg-error "does not initialize member" }
  {
    (void) helper ();
    p = nullptr;
  }
};

struct ConstexprAssignedInBody {
  int *p;
  constexpr ConstexprAssignedInBody () { p = nullptr; }
};

struct ConstexprAssignedInLoop {
  int *p;
  constexpr ConstexprAssignedInLoop ()
  {
    for (int i = 0; i != 1; ++i)
      p = nullptr;
  }
};

void trigger (bool b)
{
  ConstexprEmpty a;
  ConstexprOneBranch c (b);
  DefaultedWithNsdmi d;
  ImplicitWithNsdmi e;
  ConstexprExposeThis f;
  ConstexprAssignedInBody g;
  ConstexprAssignedInLoop h;
  use (a.p);
  use (c.p);
  use (d.p);
  use (e.p);
  use (f.p);
  use (g.p);
  use (h.p);
}
