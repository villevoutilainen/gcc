// { dg-do compile { target c++17 } }

[[profiles::enforce(std::init)]];

union ActiveNsdmi
{
  unsigned char data[16] = {};
  void *shared;
  double align;
  constexpr ActiveNsdmi () noexcept = default;
};

union ActiveMemInit
{
  struct { unsigned short a, r, g, b; } argb;
  unsigned short array[4];
  constexpr explicit ActiveMemInit (unsigned short x) noexcept
    : array{ x, x, x, x } {}
};

union ActiveBodyInit
{
  int i;
  double d;
  ActiveBodyInit (bool use_double)
  {
    if (use_double)
      d = 1.0;
    else
      d = 0.0;
  }
  ActiveBodyInit (int v)
  {
    i = v;
  }
};

struct ContainerWithUnionNsdmi
{
  ContainerWithUnionNsdmi () = default;
  union
  {
    long usedData = 0;
    ContainerWithUnionNsdmi *nextToDelete;
  };
  int count = 0;
};

ContainerWithUnionNsdmi *
ok_new_with_union_nsdmi ()
{
  // Every member (including the anonymous union via usedData = 0) is
  // initialized, so new yields a plain pointer (not [[ref_to_uninit]]).
  ContainerWithUnionNsdmi *p = new ContainerWithUnionNsdmi;
  return p;
}

ActiveNsdmi
ok_union_nsdmi ()
{
  ActiveNsdmi u;
  return u;
}

ActiveMemInit
ok_union_meminit ()
{
  ActiveMemInit u (7);
  return u;
}

ActiveBodyInit
ok_union_bodyinit ()
{
  ActiveBodyInit u (42);
  return u;
}
