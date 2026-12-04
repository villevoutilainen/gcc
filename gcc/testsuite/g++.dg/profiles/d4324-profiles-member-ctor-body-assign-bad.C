// P4222 Initialization profile, S5.1: assigning the member only on some
// path through the constructor body, or reading it before the assignment,
// does not initialize it.  The decision is made in GIMPLE
// (ip_check_deferred_member_initialization), because the front end emits
// the mem-initializers before it parses the body.
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

extern void use (int *);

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
