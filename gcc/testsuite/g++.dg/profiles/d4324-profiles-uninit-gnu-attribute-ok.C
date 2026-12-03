// P4222 Initialization profile: __attribute__((uninitialized)) is accepted
// interchangeably with [[uninit]] on local variables (e.g. Q_DECL_UNINITIALIZED).
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

void f ()
{
  int x __attribute__((uninitialized));
  int *p __attribute__((uninitialized));
  (void) x;
  (void) p;
}
