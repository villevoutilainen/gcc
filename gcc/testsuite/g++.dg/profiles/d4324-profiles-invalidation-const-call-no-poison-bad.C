// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Str
{
  char *p = nullptr;
  Str ();
  ~Str ();
  void append (const Str &);
};

void mutate_out (Str &out, const Str &in);
void fill_ptr (int **out, int *in);

// 1. Non-const member call with a local pointer-holding arg STILL poisons s!
Str
bad_nonconst_member_call ()
{
  Str s;
  Str other;
  s.append (other);
  return s; // { dg-error "returning a pointer or container" }
}

// 2. Non-const reference out-param call STILL poisons s!
Str
bad_nonconst_out_param ()
{
  Str s;
  Str other;
  mutate_out (s, other);
  return s; // { dg-error "returning a pointer or container" }
}

// 3. Non-const pointer out-param storing &local STILL poisons p!
int *
bad_fill_ptr ()
{
  int x = 1;
  int *p = nullptr;
  fill_ptr (&p, &x);
  return p; // { dg-error "returning a pointer or container" }
}
