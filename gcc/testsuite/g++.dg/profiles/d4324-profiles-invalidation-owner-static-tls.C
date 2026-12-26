// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

int *g_init [[owner]] = new int (1);

void
ok_static_init ()
{
  static int *s [[owner]] = new int (1);
  (void) s;
}

void
ok_tls_init ()
{
  thread_local int *t [[owner]] = new int (2);
  (void) t;
}

void
ok_static_assign ()
{
  static int *s [[owner]] = nullptr;
  s = new int (3);
}

void
ok_tls_assign ()
{
  thread_local int *t [[owner]] = nullptr;
  t = new int (4);
}

void
ok_global_delete ()
{
  delete g_init;
}

void
bad_unmarked_static ()
{
  static int *s = new int (1); // { dg-error "never deleted or passed on" }
  (void) s;
}

void
bad_static_double_delete ()
{
  static int *s [[owner]] = new int (1);
  delete s;
  delete s; // { dg-error "consumed again here" }
}

void
bad_static_read_after_delete ()
{
  static int *s [[owner]] = new int (1);
  delete s;
  *s = 5; // { dg-error "is read here, after possibly already being consumed" }
}

void
bad_global_double_delete ()
{
  delete g_init;
  delete g_init; // { dg-error "consumed again here" }
}

void
bad_global_read_after_delete ()
{
  delete g_init;
  *g_init = 5; // { dg-error "is read here, after possibly already being consumed" }
}
