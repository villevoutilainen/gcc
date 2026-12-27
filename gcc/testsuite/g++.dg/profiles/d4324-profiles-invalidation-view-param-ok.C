// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct View
{
  const char *p = nullptr;
  int n = 0;
  const char *data () const { return p; }
  View sub (int k) const { return { p + k, n - k }; }
};

struct Sink
{
  const char *p = nullptr;
  void prepend (const char *s, int n);
  void prepend (View v) { prepend (v.data (), v.n); }
};

const char *
ok_return_view_data (View v)
{
  return v.data ();
}

View
ok_return_view_sub (View v)
{
  return v.sub (1);
}
