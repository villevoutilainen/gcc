// P4222 Initialization profile, S5.1: assigning the member only on some
// path through the constructor body, or reading it before the assignment,
// does not initialize it.  The decision is made in GIMPLE
// (ip_check_deferred_member_initialization), because the front end emits
// the mem-initializers before it parses the body.
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

extern void use (int *);
extern void inspect (const void *);

struct NeverAssigned {
  int *p;
  NeverAssigned () {}	// { dg-error "does not initialize member" }
};

struct OneBranchOnly {
  int *p;
  OneBranchOnly (bool b) { if (b) p = nullptr; }	// { dg-error "does not initialize member" }
};

struct ReadBeforeAssigned {
  int *p;
  ReadBeforeAssigned () { use (p); p = nullptr; }	// { dg-error "does not initialize member" }
};

struct AssignedTooLateForEscape {
  int *p;
  AssignedTooLateForEscape (int **sink) { *sink = p; p = nullptr; }	// { dg-error "does not initialize member" }
};

// A loop whose trip count is not a constant may not run at all.
struct LoopMayNotRun {
  int *p;
  LoopMayNotRun (int n) { for (int i = 0; i < n; ++i) p = nullptr; }	// { dg-error "does not initialize member" }
};

// A constant-bounded loop that starts at its bound runs zero times.
struct LoopRunsZeroTimes {
  int *p;
  LoopRunsZeroTimes () { for (int i = 1; i != 1; ++i) p = nullptr; }	// { dg-error "does not initialize member" }
};

// A path that skips the store on a trip leaves the loop uninitialized.
struct LoopWithSkippedStore {
  int *p;
  // The diagnostic sits on the constructor itself, as for every case here.
  LoopWithSkippedStore (bool b)	// { dg-error "does not initialize member" }
  {
    for (int i = 0; i != 2; ++i)
      {
	if (b)
	  continue;
	p = nullptr;
      }
  }
};

struct LoopWithBreakBeforeStore {
  int *p;
  LoopWithBreakBeforeStore (bool b)	// { dg-error "does not initialize member" }
  {
    for (int i = 0; i != 1; ++i)
      {
	if (b)
	  break;
	p = nullptr;
      }
  }
};

struct LoopWithReturnBeforeStore {
  int *p;
  LoopWithReturnBeforeStore (bool b)	// { dg-error "does not initialize member" }
  {
    for (int i = 0; i != 1; ++i)
      {
	if (b)
	  return;
	p = nullptr;
      }
  }
};

struct WhileTrueBreakBeforeStore {
  int *p;
  WhileTrueBreakBeforeStore (bool b)	// { dg-error "does not initialize member" }
  {
    while (true)
      {
	if (b)
	  break;
	p = nullptr;
	break;
      }
  }
};

struct ExposeThisMemberCall {
  int *p;
  void read_p () { use (p); }
  ExposeThisMemberCall ()	// { dg-error "does not initialize member" }
  {
    read_p ();
    p = nullptr;
  }
};

struct ExposeThisVirtualCall {
  int *p;
  virtual void vf ();
  ExposeThisVirtualCall ()	// { dg-error "does not initialize member" }
  {
    vf ();
    p = nullptr;
  }
};

struct ExposeThisPtr {
  int *p;
  ExposeThisPtr ()	// { dg-error "does not initialize member" }
  {
    inspect (this);
    p = nullptr;
  }
};

struct ExposeThisAlias {
  int *p;
  ExposeThisAlias ()	// { dg-error "does not initialize member" }
  {
    ExposeThisAlias *self = this;
    inspect (self);
    p = nullptr;
  }
};

struct ExposeThisStored {
  int *p;
  ExposeThisStored (void **sink)	// { dg-error "does not initialize member" }
  {
    *sink = this;
    p = nullptr;
  }
};

struct ExposeWholeThisCopy {
  int *p;
  ExposeWholeThisCopy (ExposeWholeThisCopy *dst)	// { dg-error "does not initialize member" }
  {
    *dst = *this;
    p = nullptr;
  }
};
