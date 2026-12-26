// P4222 Initialization profile: std::now_uninit() bridges an
// unflavored value into a flavored context -- the real, motivating
// case: implementing a [[ref_to_uninit]]-declared allocator wrapper in
// terms of the real, unannotated ::malloc, which this checker has no
// way to see is equivalent to an [[uninit]]-returning allocation.
// Without now_uninit(), this would be flagged by both the
// builtin-LHS check (malloc's own unflavored result) and the return-
// statement check (my_malloc's own declared flavor).
// { dg-do compile { target c++11 } }

[[profiles::enforce(std::init)]];
[[profiles::exempt(std::init, angle_header: "cstdlib")]];
[[profiles::exempt(std::init, angle_header: "memory")]];

#include <cstddef>
#include <memory>

extern "C" void* raw_alloc (std::size_t);

[[ref_to_uninit]] void* my_malloc (std::size_t n)
{
  return std::now_uninit (raw_alloc (n));
}
