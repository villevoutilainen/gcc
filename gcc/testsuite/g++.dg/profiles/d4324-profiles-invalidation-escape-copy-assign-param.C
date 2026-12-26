// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "memory")]];

#include <memory>

// An opaque copy assignment or nesting-container member taking const T& can
// retain &rhs (which may be a local or a temporary bound to a const-ref
// parameter); the profile must diagnose these unless explicitly suppressed
// with std::no_escape.
struct OpaqueOwning
{
  const OpaqueOwning *back = nullptr;
  ~OpaqueOwning ();
  OpaqueOwning &operator= (const OpaqueOwning &rhs);
};

template <typename T>
struct OpaqueContainer
{
  const T *slot = nullptr;
  void add (const T &x);
};

void
bad_opaque_copy_assign_param (OpaqueOwning &out, const OpaqueOwning &in)
{
  out = in; // { dg-error "storing a pointer or object" }
}

void
bad_opaque_copy_assign_local (OpaqueOwning &out)
{
  OpaqueOwning loc;
  out = loc; // { dg-error "storing a pointer or object" }
}

void
bad_opaque_container_add (OpaqueContainer<OpaqueOwning> &c)
{
  OpaqueOwning loc;
  c.add (loc); // { dg-error "storing a pointer or object" }
}

void
ok_explicit_no_escape (OpaqueOwning &out, OpaqueContainer<OpaqueOwning> &c,
		       const OpaqueOwning &in)
{
  OpaqueOwning loc;
  out = std::no_escape (in);
  out = std::no_escape (loc);
  c.add (std::no_escape (loc));
}
