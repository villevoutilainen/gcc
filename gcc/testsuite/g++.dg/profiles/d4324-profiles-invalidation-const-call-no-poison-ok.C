// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Str
{
  char *p = nullptr;
  Str ();
  ~Str ();
  int find (const Str &) const;
  bool operator== (const Str &) const;
  void push_int (const int &x);
};

struct Stream
{
  int *sink = nullptr;
  Stream ();
  ~Stream ();
  Stream &operator<< (const Str &);
};

// 1. Passing local s as const Str& to a temporary Stream must NOT poison s!
Str
ok_stream_const_arg ()
{
  Str s;
  Stream () << s;
  return s;
}

// 2. Calling const member functions on s with another local must NOT poison s!
Str
ok_const_member_call ()
{
  Str s;
  Str needle;
  if (s.find (needle) == 0 && s == needle)
    return s;
  return s;
}

// 3. Passing a local scalar by const int& to a mutating member function must NOT poison s!
Str
ok_push_scalar_const_ref ()
{
  Str s;
  int x = 42;
  s.push_int (x);
  return s;
}

struct Holder
{
  Str *ptr = nullptr;
  bool inspect (const Str &) const;
  void push_scalar [[not_invalidating]] (const int &);
  Str *get ()
  {
    Str local;
    if (inspect (local))
      return ptr;
    int n = 7;
    push_scalar (n);
    return ptr;
  }
};
