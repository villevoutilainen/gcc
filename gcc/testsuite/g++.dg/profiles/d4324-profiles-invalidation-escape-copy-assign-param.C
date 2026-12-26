// { dg-do compile { target c++20 } }

[[profiles::enforce(std::invalidation)]];
[[profiles::exempt(std::invalidation, angle_header: "string")]];
[[profiles::exempt(std::invalidation, angle_header: "string_view")]];
[[profiles::exempt(std::invalidation, angle_header: "vector")]];
[[profiles::exempt(std::invalidation, angle_header: "span")]];

#include <span>
#include <string>
#include <string_view>
#include <vector>

// Copying/moving a const T& parameter or non-dangling local into an out-param
// or member of the same owning type T (or a container nesting T) is safe.
struct Box
{
  std::string a, b;
  Box (const std::string &s)
  {
    a = std::string ("hello");
    b = s;
  }
};

void
ok_assign_and_push (std::string &out, std::vector<std::string> &v,
		    std::span<int> &out_sp, const std::string &in,
		    const std::span<int> &in_sp)
{
  std::string loc ("hi");
  out = loc;
  out = in;
  out = std::string ("tmp");
  v.push_back (in);
  v.push_back (loc);
  out_sp = in_sp;
}

// Borrowing a const std::string& parameter into a non-owning view (or storing
// a local-pointing span) must STILL be diagnosed.
void
bad_view_from_const_ref (std::string_view &out_sv, const std::string &in)
{
  out_sv = in; // { dg-error "storing a pointer or object" }
}

void
bad_local_span (std::span<int> &out_sp)
{
  int loc = 1;
  std::span<int> s (&loc, 1);
  out_sp = s; // { dg-error "storing a pointer or object" }
}
