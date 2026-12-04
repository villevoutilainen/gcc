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
