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

// A loop whose body may not run is not proved, by design: the check is
// a structural dominance test, so 'for (int i = 0; i != n; ++i) p = ...'
// stays conservatively diagnosed.  'do ... while' has no such path.
struct AssignedInDoWhile {
  int *p;
  AssignedInDoWhile () { do { p = nullptr; } while (false); }
};

struct ExplicitlyUninit {
  int *p [[uninit]];
  ExplicitlyUninit () {}
};

void ok (bool b)
{
  AssignedInBody a;
  AssignedBothBranches c (b);
  AssignedInDoWhile d;
  ExplicitlyUninit e;
  use (a.p);
  use (c.p);
  use (d.p);
  use (e.p);
}
