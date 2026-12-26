// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

void sink (int *p [[owner]]);

struct Box
{
  int *m [[owner]];
  void use ();
};

int *glob_owner [[owner]] = nullptr;

void
before_sink ()
{
  int *q [[owner]] = new int (7);
  int *a = q;
  int &r = *q;
  *a = 1;
  r = 2;
  sink (q);
}

void
glob_owner_transfer ()
{
  int *q [[owner]] = new int (7);
  glob_owner = q;
}

void
static_tls_owner ()
{
  static int *s [[owner]] = nullptr;
  thread_local int *t [[owner]] = nullptr;
  s = new int (1);
  t = new int (2);
}

void
box_owner_use ()
{
  Box b{ nullptr };
  int *q [[owner]] = new int (7);
  b.m = q;
  b.use ();
}
