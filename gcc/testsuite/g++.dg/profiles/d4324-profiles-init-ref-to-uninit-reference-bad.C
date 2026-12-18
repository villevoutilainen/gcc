// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];

void take_plain_ref (int &r);
[[ref_to_uninit]] int &get_uninit_ref ();
int &get_plain_ref ();

struct Holder { int &r [[ref_to_uninit]]; };

int
bad_read_before_write ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  return r; // { dg-error "read before it is definitely assigned" }
}

void
bad_bind_to_initialized ()
{
  int y = 5;
  int &r [[ref_to_uninit]] = y; // { dg-error "assigning a pointer not marked" }
  (void) r;
}

void
bad_strip_to_plain_ref ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  int &plain = r; // { dg-error "assigning a pointer marked" }
  (void) plain;
}

void
bad_strip_to_plain_ptr ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  int *plain = &r; // { dg-error "assigning a pointer marked" }
  (void) plain;
}

void
bad_pass_to_plain_ref ()
{
  [[uninit]] int x;
  int &r [[ref_to_uninit]] = x;
  take_plain_ref (r); // { dg-error "refers to \[^\n\]*uninit\[^\n\]* memory but its parameter is not marked" }
}

void
bad_param_strip (int &r [[ref_to_uninit]])
{
  int &plain = r; // { dg-error "assigning a pointer marked" }
  (void) plain;
  take_plain_ref (r); // { dg-error "refers to \[^\n\]*uninit\[^\n\]* memory but its parameter is not marked" }
}

void
bad_holder_member (Holder h)
{
  take_plain_ref (h.r); // { dg-error "refers to \[^\n\]*uninit\[^\n\]* memory but its parameter is not marked" }
}

void
bad_return_ref_mismatch ()
{
  int &plain = get_uninit_ref (); // { dg-error "assigning a pointer marked" }
  (void) plain;
  int &r [[ref_to_uninit]] = get_plain_ref (); // { dg-error "assigning a pointer not marked" }
  (void) r;
}
