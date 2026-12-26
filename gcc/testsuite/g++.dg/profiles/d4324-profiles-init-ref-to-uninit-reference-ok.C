// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
#include <memory>

void take_uninit_ref (int &r [[ref_to_uninit]]);
void init_ref (int &r [[must_init]]) { r = 42; }
[[ref_to_uninit]] int &get_uninit_ref ();

struct S { int a; int b; };

struct Holder { int &r [[ref_to_uninit]]; };

int
ok_write_read_var ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  r = 42;
  return x;
}

int
ok_write_read_ref ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  r = 42;
  return r;
}

int
ok_must_init_call ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  init_ref (r);
  return x;
}

int
ok_now_init_in_place ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  std::now_init_in_place (r);
  return x;
}

int
ok_addr_of_ref ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  int *p [[ref_to_uninit]] = &r;
  *p = 7;
  return x;
}

void
ok_param_and_member (int &r [[ref_to_uninit]], Holder h)
{
  take_uninit_ref (r);
  take_uninit_ref (h.r);
  int *p [[ref_to_uninit]] = &r;
  (void) p;
}

void
ok_return_ref ()
{
  int &r [[ref_to_uninit]] = get_uninit_ref ();
  take_uninit_ref (r);
}

void
ok_agg_member_ref ()
{
  [[uninit]] S s;
  int &r [[ref_to_uninit]] = s.a;
  r = 1;
  (void) r;
}
