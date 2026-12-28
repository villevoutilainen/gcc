// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Elem {};

struct List
{
  Elem **d = nullptr;
  Elem *const &at (long i) const noexcept { return d[i]; }
};

struct Holder
{
  List m_engines;
};

struct Rect
{
  int x, y, w, h;
};

struct WithPtr
{
  int *p = nullptr;
};

struct Sink
{
  void *opaque = nullptr;
  void store (const WithPtr &w);
};

const Rect &pick_ref (const Rect &a, const Rect &b);
const Rect *addr_of (const Rect &r);

// 1. Reading element from a local Holder's member List still caught.
Elem *
bad_local_member_at ()
{
  Holder h;
  return h.m_engines.at (0); // { dg-error "returning a pointer or container" }
}

// 2. Reading element from a const List& parameter (may bind to temporary) still caught.
Elem *
bad_const_ref_list_at (const List &l, int i)
{
  return l.at (i); // { dg-error "returning a pointer or container" }
}

// 3. Returning reference from a reference-returning callee taking const Rect& still caught.
const Rect &
bad_return_ref_from_const_ref (const Rect &a, const Rect &b)
{
  return pick_ref (a, b); // { dg-error "returning a pointer or container" }
}

// 4. Returning pointer from a pointer-returning callee taking const Rect& still caught.
const Rect *
bad_return_ptr_from_const_ref (const Rect &r)
{
  return addr_of (r); // { dg-error "returning a pointer or container" }
}

// 5. Forwarding const T& for a pointer-bearing struct to a mutating call still caught.
void
bad_fwd_pointer_bearing_const_ref (Sink *s, const WithPtr &w)
{
  s->store (w); // { dg-error "storing a pointer or object" }
}
