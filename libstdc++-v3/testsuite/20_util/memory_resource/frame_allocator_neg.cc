// { dg-do compile { target c++17 } }
// { dg-additional-options "-Wunused-result" }

// P4506R0: rejected uses and [[nodiscard]] checks for frame allocator API.

#include <memory_resource>

void
test_nodiscard_and_deleted(std::pmr::memory_resource* mr)
{
  std::pmr::get_current_frame_allocator(); // { dg-warning "ignoring return value" }
  std::pmr::frame_allocator_guard{mr};     // { dg-warning "ignoring return value" }
  std::pmr::frame_allocator_guard{};       // { dg-warning "ignoring return value" }

  std::pmr::frame_allocator_guard g1 = mr; // { dg-error "conversion" }
  std::pmr::frame_allocator_guard g2(mr);
  std::pmr::frame_allocator_guard g3(g2);  // { dg-error "deleted" }
  g2 = g2;                                 // { dg-error "deleted" }
}
