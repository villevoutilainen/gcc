// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency(threads: none))]];
[[profiles::exempt(std::sequential, angle_header: "algorithm")]];
[[profiles::exempt(std::sequential, angle_header: "atomic")]];
[[profiles::exempt(std::sequential, angle_header: "memory")]];
[[profiles::exempt(std::sequential, angle_header: "mutex")]];
[[profiles::exempt(std::sequential, angle_header: "vector")]];

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

static_assert (__cpp_lib_now_exclusive >= 202612L);

// Under std::sequential / std::concurrency(threads: none), mutable globals,
// mutexes, atomics, sequential algorithms, and [[confined]] external calls
// are all accepted with zero sharing/locking annotations (Paper A §1-§3).
int g_counter = 0;
std::mutex g_m;
std::atomic<int> g_a{0};

void ext_confined (std::vector<int> &v [[confined]]);
void ext_const (const std::vector<int> &v);

void
ok_sequential (std::vector<int> &v)
{
  ++g_counter;
  std::sort (v.begin (), v.end ());
  ext_confined (v);
  ext_const (v);
}
