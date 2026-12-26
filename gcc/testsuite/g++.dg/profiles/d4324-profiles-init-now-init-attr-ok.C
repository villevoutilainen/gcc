// { dg-do compile { target c++14 } }

[[profiles::enforce(std::init)]];

// P4416R0 [dcl.attr.nowinit]: [[now_init]] treats all [[ref_to_uninit]] params
// as [[must_init]] for callers while waiving the body initialization check.
int read_bytes [[now_init]] (char *p [[ref_to_uninit]], int max);

void fill_unchecked [[now_init]] (int *p [[ref_to_uninit]])
{
  (void) p; // body check waived by [[now_init]]
}

void fill_must_unchecked [[now_init]] (int *p [[must_init]])
{
  (void) p; // body check waived even when param is [[must_init]]
}

void fill_two [[now_init]] (int *a [[ref_to_uninit]], int *b [[ref_to_uninit]])
{
  (void) a;
  (void) b;
}

void fill_redecl [[now_init]] (int *p [[ref_to_uninit]]);
void fill_redecl (int *p) { (void) p; }

int
use_all ()
{
  char buf [[uninit]] [16];
  read_bytes (buf, 16);
  char c = buf[0];

  int x [[uninit]];
  fill_unchecked (&x);

  int y [[uninit]];
  fill_must_unchecked (&y);

  int a [[uninit]];
  int b [[uninit]];
  fill_two (&a, &b);

  int z [[uninit]];
  fill_redecl (&z);

  return c + x + y + a + b + z;
}
