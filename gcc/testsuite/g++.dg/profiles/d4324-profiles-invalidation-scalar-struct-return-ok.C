// { dg-do compile { target c++17 } }

[[profiles::enforce(std::invalidation)]];

struct Rect
{
  int x = 0, y = 0, w = 0, h = 0;
};

struct Flags
{
  int bits = 0;
};

struct Widget
{
  int *data = nullptr;
  Rect rect () const;
  void resize (int w, int h);
};

struct File
{
  int *fd = nullptr;
  File ();
  ~File ();
  Flags permissions () const;
};

// 1. Pure-scalar struct returned by value cannot hold a pointer/iterator
//    into the receiver, so mutating Widget afterward cannot invalidate it.
int
ok_scalar_struct_across_mutation (Widget &w)
{
  Rect r = w.rect ();
  w.resize (100, 200);
  return r.x + r.w;
}

// 2. Returning a pure-scalar struct (e.g. QFlags) from a temporary object
//    whose destructor runs before the return is completely safe.
Flags
ok_temp_scalar_struct_return ()
{
  return File ().permissions ();
}

// 3. Copying a scalar or pure-scalar struct field out of an object cannot
//    bind to the object across a subsequent mutation.
struct Box
{
  int count = 0;
  Rect bounds;
  void grow ();
};

int
ok_scalar_field_copy_across_mutation (Box &b)
{
  int old_count = b.count;
  Rect old_bounds = b.bounds;
  b.grow ();
  return old_count + old_bounds.w;
}
