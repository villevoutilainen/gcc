// { dg-do compile { target c++20 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "memory")]];
[[profiles::exempt(std::init, angle_header: "new")]];

#include <memory>
#include <new>

void
ok_allocators_and_operator_new ()
{
  std::allocator<int> a;
  int *p1 [[ref_to_uninit]] = a.allocate (1);
  int *init1 = std::construct_at (p1, 42);
  std::destroy_at (init1);
  a.deallocate (init1, 1);

  int *p2 [[ref_to_uninit]] = std::allocator_traits<std::allocator<int>>::allocate (a, 1);
  int *init2 = std::construct_at (p2, 7);
  std::destroy_at (init2);
  a.deallocate (init2, 1);

  void *raw1 [[ref_to_uninit]] = ::operator new (sizeof (int));
  ::operator delete (raw1);

  void *raw2 [[ref_to_uninit]] = ::operator new[] (16);
  ::operator delete[] (raw2);

  int *ok_new = new int (5);
  delete ok_new;
}
