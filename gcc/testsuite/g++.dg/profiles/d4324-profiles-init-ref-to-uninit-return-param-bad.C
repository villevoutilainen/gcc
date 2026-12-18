// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

int *
bad_ptr (int *p [[ref_to_uninit]])
{
  return p; // { dg-error "returning a pointer marked" }
}

int &
bad_ref (int &r [[ref_to_uninit]])
{
  return r; // { dg-error "returning a pointer marked" }
}

template <typename T>
T *
bad_tmpl (T *p [[ref_to_uninit]])
{
  return p; // { dg-error "returning a pointer marked" }
}

int *
bad_must_init (int *p [[must_init]]) // { dg-error "may return without the pointee" }
{
  return p;
}

int *
use_tmpl (int *p [[ref_to_uninit]])
{
  return bad_tmpl (p);
}
