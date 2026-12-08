// P4222 Initialization profile, S5.1: a member with neither a
// mem-initializer nor an NSDMI is initialized just as well by an
// assignment in the constructor body, as long as it is definitely
// assigned on every path before it is read and before the object is
// exposed.  The front end cannot see the body, so this is decided in
// GIMPLE (ip_check_deferred_member_initialization).
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

extern void use (int *);

struct AssignedInBody {
  int *p;
  int *q;
  int *r;
  AssignedInBody ()
  {
    p = nullptr;
    this->q = nullptr;	// qualified, still the same member
    r = nullptr;
  }
};

struct AssignedBothBranches {
  int *p;
  AssignedBothBranches (bool b) { if (b) p = nullptr; else p = nullptr; }
};

// A loop that provably runs at least once has no exit from its first
// test, so a store in its body dominates every path out.
struct AssignedInDoWhile {
  int *p;
  AssignedInDoWhile () { do { p = nullptr; } while (false); }
};

struct AssignedInConstantFor {
  int *p;
  int *q;
  AssignedInConstantFor ()
  {
    for (int i = 0; i != 1; ++i)
      p = nullptr;
    for (int i = 0; i < 3; ++i)
      q = nullptr;
  }
};

// The inner loop's exit is only what makes the outer one provable, so
// the closure has to iterate to a fixpoint.
struct AssignedInNestedFor {
  int *p;
  AssignedInNestedFor ()
  {
    for (int i = 0; i != 1; ++i)
      for (int j = 0; j != 1; ++j)
	p = nullptr;
  }
};

struct AssignedInWhile {
  int *p;
  AssignedInWhile ()
  {
    int i = 0;
    while (i != 5)
      {
	p = nullptr;
	++i;
      }
  }
};

struct AssignedInWhileTrueBreak {
  int *p;
  AssignedInWhileTrueBreak ()
  {
    while (true)
      {
	p = nullptr;
	break;
      }
  }
};

struct ReadAfterMustRunLoop {
  int *p;
  ReadAfterMustRunLoop ()
  {
    for (int i = 0; i != 1; ++i)
      p = nullptr;
    use (p);
  }
};

struct EmptyBase { EmptyBase (); };
struct NonEmptyBase { int b; NonEmptyBase (); };
struct VBase { int v; VBase (); };
struct MemberObj { int x; MemberObj (); };
extern void inspect (const void *);

struct SubobjectsAndCallAfterInit : EmptyBase, NonEmptyBase, virtual VBase {
  MemberObj m;
  int *p;
  void helper () { use (p); }
  SubobjectsAndCallAfterInit ()
  {
    SubobjectsAndCallAfterInit *self = this;
    (void) self;
    p = nullptr;
    helper ();
    inspect (this);
  }
};

void must_init_read_after_loop (int *p [[must_init]])
{
  for (int i = 0; i != 1; ++i)
    *p = 42;
  int x = *p;
  (void) x;
}

struct ExplicitlyUninit {
  int *p [[uninit]];
  ExplicitlyUninit () {}
};

void ok (bool b)
{
  AssignedInBody a;
  AssignedBothBranches c (b);
  AssignedInDoWhile d;
  AssignedInConstantFor e2;
  AssignedInNestedFor e3;
  AssignedInWhile f2;
  AssignedInWhileTrueBreak f3;
  ReadAfterMustRunLoop g;
  SubobjectsAndCallAfterInit h;
  ExplicitlyUninit e;
  use (a.p);
  use (c.p);
  use (d.p);
  use (e2.p);
  use (e2.q);
  use (e3.p);
  use (f2.p);
  use (f3.p);
  use (g.p);
  use (h.p);
  use (e.p);
}
