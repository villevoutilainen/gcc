// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

struct Plain { int a; int b; };
struct PartialNsdmi { int a = 1; int b; }; // { dg-error "does not initialize member" }

void take_init (int *p);

int *
bad_return ()
{
  return new int; // { dg-error "not itself marked" }
}

void
bad_cases (int n)
{
  int *p1 = new int; // { dg-error "not marked" }
  int *p2 = new int[4]; // { dg-error "not marked" }
  int *p3 = new int[n]; // { dg-error "not marked" }
  Plain *p4 = new Plain; // { dg-error "not marked" }
  PartialNsdmi *p5 = new PartialNsdmi; // { dg-error "not marked" }
  int *p6 [[ref_to_uninit]] = new int (0); // { dg-error "not marked" }
  take_init (new int); // { dg-error "refers to" }
  (void) p1; (void) p2; (void) p3; (void) p4; (void) p5; (void) p6;
}
