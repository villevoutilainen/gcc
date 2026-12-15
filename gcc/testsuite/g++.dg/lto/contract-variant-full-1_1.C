[[gnu::noinline]] inline int
f (int x) pre (x > 10)
{
  return x;
}

[[gnu::noinline]] inline int
g (int x)
{
  return f (x) + 1;
}

[[gnu::noinline]] inline int
same_f (int y) pre (y > 0)
{
  return y + 2;
}

struct B
{
  [[gnu::noinline]] virtual int v (int x) { contract_assert (x > 10); return x; }
  virtual ~B () = default;
};

int
via_other (int x)
{
  B b;
  B *bp = &b;
  return g (x) + bp->v (x);
}

int (*other_same_f_addr ()) (int)
{
  return &same_f;
}
