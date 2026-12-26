// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

struct Wrap
{
  int *d = nullptr;
  Wrap () = default;
  Wrap (const Wrap &);
};

Wrap
copy_clean ()
{
  Wrap tmp;
  Wrap r (tmp);
  return r;
}

Wrap
copy_dangling ()
{
  int loc = 1;
  Wrap tmp;
  tmp.d = &loc;
  Wrap r (tmp);
  return r; // { dg-error "may hold a pointer to a local" }
}

Wrap
copy_loop_dangling () // { dg-error "may hold a pointer to a local" }
{
  int loc = 1;
  Wrap tmp;
  for (int i = 0; i < 2; ++i)
    {
      if (i == 1)
	{
	  Wrap r (tmp);
	  return r;
	}
      tmp.d = &loc;
    }
  return Wrap ();
}

using Fn1 = void (*) (Wrap *);

Wrap
copy_after_indirect (Fn1 fn)
{
  Wrap tmp;
  fn (&tmp);
  Wrap r (tmp);
  return r; // { dg-error "may hold a pointer to a local" }
}
