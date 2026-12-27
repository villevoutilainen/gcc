// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct View
{
  const char *p = nullptr;
  int n = 0;
  const char *data () const;
};

struct OwningStr
{
  char *p = nullptr;
  OwningStr ();
  ~OwningStr ();
  const char *data () const;
};

struct ScalarBox
{
  int x = 0;
  const int *addr () const { return &x; }
};

// 1. By-value owning parameter owns storage destroyed on return — must fail!
const char *
bad_owning_param_data (OwningStr s)
{
  return s.data (); // { dg-error "returning a pointer or container" }
}

// 2. Pointer-free by-value struct parameter returning &x — must fail!
const int *
bad_scalar_param_addr (ScalarBox b)
{
  return b.addr (); // { dg-error "returning a pointer or container" }
}

// 3. View parameter rebound to a local buffer inside the function — must fail!
const char *
bad_view_param_rebound_to_local (View v)
{
  char buf[4] = {};
  v.p = buf;
  return v.data (); // { dg-error "returning a pointer or container" }
}
