// { dg-do compile { target c++20 } }

[[profiles::enforce(std::sequential)]];
[[profiles::exempt(std::sequential, angle_header: "algorithm")]];
[[profiles::exempt(std::sequential, angle_header: "execution")]];
[[profiles::exempt(std::sequential, angle_header: "future")]];
[[profiles::exempt(std::sequential, angle_header: "thread")]];
[[profiles::exempt(std::sequential, angle_header: "vector")]];

#include <algorithm>
#include <execution>
#include <future>
#include <thread>
#include <vector>

void submit (int &x [[cross_thread]]);
void ext_unannotated (std::vector<int> &v);

void
bad_sequential (std::vector<int> &v, int &x)
{
  std::sort (std::execution::par, v.begin (), v.end ()); // { dg-error "calling parallel algorithm" }
  std::jthread t ([&] { v.push_back (1); }); // { dg-error "not permitted under the 'std::sequential' profile" }
  auto fut = std::async (std::launch::deferred, [] { return 1; }); // { dg-error "calling 'std::async' is not permitted" }
  (void) fut;
  submit (x); // { dg-error "through a .*cross_thread.* parameter is not permitted" }
  ext_unannotated (v); // { dg-error "calling unannotated external function" }
}
