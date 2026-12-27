// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Base
{
  int x = 0;
};

struct NonFinalOwner
{
  Base *p [[owner]] = nullptr;
  NonFinalOwner ();
  NonFinalOwner &operator= (const NonFinalOwner &);
  ~NonFinalOwner () { delete p; }
};

struct VoidOwner
{
  void *p [[owner]] = nullptr;
  VoidOwner ();
  VoidOwner &operator= (const VoidOwner &);
  ~VoidOwner ();
};

struct PtrLeaf final
{
  int *q = nullptr;
};

struct PtrLeafOwner
{
  PtrLeaf *p [[owner]] = nullptr;
  PtrLeafOwner ();
  PtrLeafOwner &operator= (const PtrLeafOwner &);
  ~PtrLeafOwner () { delete p; }
};

struct ScalarBuf
{
  int *p [[owner]] = nullptr;
  ScalarBuf ();
  ~ScalarBuf () { delete p; }
  const int *data () const;
};

// 1. Non-final class pointee can hold a Derived with &local — must stay checked.
void
bad_nonfinal_owner (NonFinalOwner &out)
{
  NonFinalOwner loc;
  out = loc; // { dg-error "storing a pointer or object" }
}

// 2. void* [[owner]] can point to anything — must stay checked.
void
bad_void_owner (VoidOwner &out)
{
  VoidOwner loc;
  out = loc; // { dg-error "storing a pointer or object" }
}

// 3. Final class pointee that itself holds a non-owning pointer — must stay checked.
void
bad_ptrleaf_owner (PtrLeafOwner &out)
{
  PtrLeafOwner loc;
  out = loc; // { dg-error "storing a pointer or object" }
}

// 4. Returning a pointer into a temporary ScalarBuf — ip_type_may_own_storage_p
//    must STILL catch this!
const int *
bad_view_into_temp_owner ()
{
  return ScalarBuf ().data (); // { dg-error "returning a pointer or container" }
}
