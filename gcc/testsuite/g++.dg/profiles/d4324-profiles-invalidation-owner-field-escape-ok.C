// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct ScalarBuf
{
  int *p [[owner]] = nullptr;
  ScalarBuf ();
  ScalarBuf (const ScalarBuf &);
  ScalarBuf &operator= (const ScalarBuf &);
  ~ScalarBuf () { delete p; }
};

struct FinalLeaf final
{
  int x = 0;
  double y = 0.0;
};

struct FinalOwner
{
  FinalLeaf *p [[owner]] = nullptr;
  FinalOwner ();
  FinalOwner &operator= (const FinalOwner &);
  ~FinalOwner () { delete p; }
};

ScalarBuf
ok_return_scalar_owner (const int &n)
{
  ScalarBuf b;
  (void) n;
  return b;
}

void
ok_assign_scalar_owner (ScalarBuf &out, const ScalarBuf &in)
{
  ScalarBuf loc;
  out = in;
  out = loc;
}

void
ok_assign_final_owner (FinalOwner &out, const FinalOwner &in)
{
  FinalOwner loc;
  out = in;
  out = loc;
}
