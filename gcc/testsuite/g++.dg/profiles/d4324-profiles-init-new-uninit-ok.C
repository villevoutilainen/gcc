// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

struct Plain { int a; int b; };
struct AllNsdmi { int a = 1; int b = 2; };
struct HasCtor { int a; HasCtor (); };

void take_uninit (int *p [[ref_to_uninit]]);

int *
make_uninit [[ref_to_uninit]] ()
{
  return new int;
}

void
ok_cases (int n)
{
  int *p1 [[ref_to_uninit]] = new int;
  int *p2 = new int (0);
  int *p3 = new int{};
  int *p4 [[ref_to_uninit]] = new int[4];
  int *p5 = new int[4]{};
  int *p6 [[ref_to_uninit]] = new int[n];
  Plain *p7 [[ref_to_uninit]] = new Plain;
  Plain *p8 = new Plain{};
  AllNsdmi *p9 = new AllNsdmi;
  HasCtor *p10 = new HasCtor;
  take_uninit (new int);
  (void) p1; (void) p2; (void) p3; (void) p4; (void) p5;
  (void) p6; (void) p7; (void) p8; (void) p9; (void) p10;
}
