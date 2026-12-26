// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
#include <memory>

int *
ok_must_init (int *p [[must_init]])
{
  *p = 42;
  return p;
}

[[ref_to_uninit]] int *
ok_pass_ptr (int *p [[ref_to_uninit]])
{
  return p;
}

[[ref_to_uninit]] int &
ok_pass_ref (int &r [[ref_to_uninit]])
{
  return r;
}

void take_plain (int *);
void take_plain_ref (int &);

int
ok_std_hatches (int *raw)
{
  [[uninit]] int a;
  int *pa = std::now_init (&a);
  [[uninit]] int b;
  int &rb = std::now_init_in_place (b);
  [[uninit]] int c;
  take_plain_ref (std::escape_uninit (c));
  std::now_init_in_place (c);
  [[uninit]] int d;
  int *pd [[ref_to_uninit]] = &d;
  take_plain (std::escape_ref_to_uninit (pd));
  std::now_init_in_place (d);
  int *q [[ref_to_uninit]] = std::now_uninit (raw);
  (void) q;
  return *pa + rb + c + d;
}
