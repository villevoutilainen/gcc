// { dg-do compile { target c++14 } }

[[profiles::enforce(std::invalidation)]];

struct Pair
{
  int x;
  int y;
};

struct Box
{
  int *m [[owner]];
};

struct Ref
{
  int *p;
  void use ();
};

struct Poly
{
  virtual ~Poly () = default;
  virtual void foo ();
};

void sink (int *p [[owner]]);
void sink_s (Pair *p [[owner]]);
void peek_void (void *p);

int *glob_owner [[owner]] = nullptr;
int *glob_unmarked = nullptr; // { dg-error "never deleted or passed on" }

void
ptr_sink ()
{
  int *q [[owner]] = new int (7);
  int *a = q;
  sink (q);
  *a = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
ref_sink ()
{
  int *q [[owner]] = new int (7);
  int &r = *q;
  sink (q);
  r = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
subobj_x ()
{
  Pair *q [[owner]] = new Pair{ 1, 2 };
  int *m = &q->x;
  sink_s (q);
  *m = 3; // { dg-error "is read here, after possibly already being consumed" }
}

void
subobj_y ()
{
  Pair *q [[owner]] = new Pair{ 1, 2 };
  int *m = &q->y;
  sink_s (q);
  *m = 3; // { dg-error "is read here, after possibly already being consumed" }
}

void
member_deref ()
{
  Pair *q [[owner]] = new Pair{ 1, 2 };
  Pair *a = q;
  sink_s (q);
  a->y = 3; // { dg-error "is read here, after possibly already being consumed" }
}

void
ptr_arith ()
{
  int *q [[owner]] = new int[4]{};
  int *e = q + 2;
  sink (q);
  *e = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
cast_alias ()
{
  int *q [[owner]] = new int (7);
  void *vp = q;
  sink (q);
  peek_void (vp); // { dg-error "is read here, after possibly already being consumed" }
}

void
glob_transfer ()
{
  int *q [[owner]] = new int (7);
  int *a = q;
  glob_owner = q;
  *a = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
field_ref (Box &b)
{
  int *q [[owner]] = new int (7);
  int &r = *q;
  b.m = q;
  r = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
phi_alias (bool c, int *other)
{
  int *q [[owner]] = new int (7);
  int *a = c ? q : other;
  sink (q);
  *a = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
struct_field_read ()
{
  int *q [[owner]] = new int (7);
  Ref r{ q };
  sink (q);
  *r.p = 1; // { dg-error "is read here, after possibly already being consumed" }
}

void
struct_method ()
{
  int *q [[owner]] = new int (7);
  Ref r{ q };
  sink (q);
  r.use (); // { dg-error "is read here, after possibly already being consumed" }
}

void
lambda_capture ()
{
  int *q [[owner]] = new int (7);
  auto fn = [q] { *q = 1; };
  sink (q);
  fn (); // { dg-error "is read here, after possibly already being consumed" }
}

void
virt_call_after_delete ()
{
  Poly *p [[owner]] = new Poly;
  Poly *a = p;
  delete p;
  a->foo (); // { dg-error "is read here, after possibly already being consumed" }
}

void
unmarked_glob_new ()
{
  glob_unmarked = new int (9);
}
