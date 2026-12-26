// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "functional")]];
[[profiles::exempt(std::invalidation, angle_header: "span")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];

#include <functional>
#include <span>
#include <vector>

int *glob_ptr = nullptr;
int *glob_arr[4] = {};
struct Holder
{
  int *p = nullptr;
  Holder *sub = nullptr;
  void set_p ();
  void set_sub ();
};
Holder glob_holder;
std::vector<int *> glob_vec;
std::function<void ()> glob_fn;

void
store_glob ()
{
  int x = 1;
  glob_ptr = &x; // { dg-error "storing a pointer or object" }
}

void
store_static ()
{
  static int *sp = nullptr;
  int x = 1;
  sp = &x; // { dg-error "storing a pointer or object" }
}

void
store_tls ()
{
  thread_local int *tp = nullptr;
  int x = 1;
  tp = &x; // { dg-error "storing a pointer or object" }
}

void
store_glob_arr (int i)
{
  int x = 1;
  glob_arr[i] = &x; // { dg-error "storing a pointer or object" }
}

void
store_glob_field ()
{
  int x = 1;
  glob_holder.p = &x; // { dg-error "storing a pointer or object" }
}

void
store_glob_struct ()
{
  int x = 1;
  Holder h{ &x };
  glob_holder = h; // { dg-error "storing a pointer or object" }
}

void
store_glob_vec_push ()
{
  int x = 1;
  glob_vec.push_back (&x); // { dg-error "storing a pointer or object" }
}

void
store_glob_vec_idx ()
{
  int x = 1;
  glob_vec[0] = &x; // { dg-error "storing a pointer or object" }
}

void
store_out_ptr (int **out)
{
  int x = 1;
  *out = &x; // { dg-error "storing a pointer or object" }
}

void
store_out_ref (int *&out)
{
  int x = 1;
  out = &x; // { dg-error "storing a pointer or object" }
}

void
store_out_field (Holder &h)
{
  int x = 1;
  h.p = &x; // { dg-error "storing a pointer or object" }
}

void
Holder::set_p ()
{
  int x = 1;
  this->p = &x; // { dg-error "storing a pointer or object" }
}

void
Holder::set_sub ()
{
  int x = 1;
  this->sub->p = &x; // { dg-error "storing a pointer or object" }
}

void
store_out_vec_push (std::vector<int *> &v)
{
  int x = 1;
  v.push_back (&x); // { dg-error "storing a pointer or object" }
}

void
store_out_vec_idx (std::vector<int *> &v)
{
  int x = 1;
  v[0] = &x; // { dg-error "storing a pointer or object" }
}

void
store_out_span_vec (std::vector<std::span<const int>> &v)
{
  std::vector<int> loc (3);
  v.push_back (loc); // { dg-error "storing a pointer or object" }
}

void
store_out_nested_bad (std::vector<std::vector<int *>> &v)
{
  int x = 1;
  std::vector<int *> loc;
  loc.push_back (&x);
  v.push_back (loc); // { dg-error "storing a pointer or object" }
}

void
store_glob_lambda ()
{
  int x = 1;
  glob_fn = [&x] { x = 2; }; // { dg-error "storing a pointer or object" }
}

void
store_out_lambda (std::function<void ()> &fn)
{
  int x = 1;
  fn = [&x] { x = 2; }; // { dg-error "storing a pointer or object" }
}
