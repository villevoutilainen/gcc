// { dg-do run { target c++17 } }
// { dg-additional-options "-pthread" { target pthread } }

// P4506R0: std::pmr::get_current_frame_allocator, set_current_frame_allocator,
// and frame_allocator_guard.

#include <memory_resource>
#include <type_traits>
#include <testsuite_hooks.h>
#ifdef _GLIBCXX_HAS_GTHREADS
# include <thread>
#endif

#ifndef __glibcxx_frame_allocator
# error "__glibcxx_frame_allocator not defined"
#endif

static_assert(std::is_nothrow_default_constructible_v<
		std::pmr::frame_allocator_guard>);
static_assert(std::is_nothrow_constructible_v<
		std::pmr::frame_allocator_guard, std::pmr::memory_resource*>);
static_assert(!std::is_convertible_v<
		std::pmr::memory_resource*, std::pmr::frame_allocator_guard>);
static_assert(std::is_nothrow_destructible_v<std::pmr::frame_allocator_guard>);
static_assert(!std::is_copy_constructible_v<std::pmr::frame_allocator_guard>);
static_assert(!std::is_copy_assignable_v<std::pmr::frame_allocator_guard>);
static_assert(!std::is_move_constructible_v<std::pmr::frame_allocator_guard>);
static_assert(!std::is_move_assignable_v<std::pmr::frame_allocator_guard>);
static_assert(noexcept(std::pmr::get_current_frame_allocator()));
static_assert(noexcept(std::pmr::set_current_frame_allocator(nullptr)));
static_assert(noexcept(std::declval<std::pmr::frame_allocator_guard&>().restore()));

struct dummy_resource final : std::pmr::memory_resource
{
  void* do_allocate(std::size_t n, std::size_t a) override
  { return std::pmr::new_delete_resource()->allocate(n, a); }

  void do_deallocate(void* p, std::size_t n, std::size_t a) override
  { std::pmr::new_delete_resource()->deallocate(p, n, a); }

  bool do_is_equal(const std::pmr::memory_resource& o) const noexcept override
  { return this == &o; }
};

void
test_basic_get_set()
{
  dummy_resource r1, r2;
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);

  std::pmr::set_current_frame_allocator(&r1);
  VERIFY(std::pmr::get_current_frame_allocator() == &r1);

  std::pmr::set_current_frame_allocator(&r2);
  VERIFY(std::pmr::get_current_frame_allocator() == &r2);

  std::pmr::set_current_frame_allocator(nullptr);
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
}

void
test_guard_scoping()
{
  dummy_resource r1, r2, r3;
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);

  {
    std::pmr::frame_allocator_guard g1(&r1);
    VERIFY(std::pmr::get_current_frame_allocator() == &r1);

    {
      std::pmr::frame_allocator_guard g2(&r2);
      VERIFY(std::pmr::get_current_frame_allocator() == &r2);

      // Guard with nullptr temporarily clears the slot.
      {
	std::pmr::frame_allocator_guard g3(nullptr);
	VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
      }
      VERIFY(std::pmr::get_current_frame_allocator() == &r2);
    }
    VERIFY(std::pmr::get_current_frame_allocator() == &r1);

    // Same-allocator guard must still restore if inner code mutates the slot.
    {
      std::pmr::frame_allocator_guard same(&r1);
      VERIFY(std::pmr::get_current_frame_allocator() == &r1);
      std::pmr::set_current_frame_allocator(&r3);
      VERIFY(std::pmr::get_current_frame_allocator() == &r3);
    }
    VERIFY(std::pmr::get_current_frame_allocator() == &r1);
  }
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
}

void
test_default_guard_and_restore()
{
  dummy_resource r1, r2, r3;
  std::pmr::frame_allocator_guard outer(&r1);

  // Default-constructed guard saves without changing slot, restores on exit.
  {
    std::pmr::frame_allocator_guard save;
    VERIFY(std::pmr::get_current_frame_allocator() == &r1);
    std::pmr::set_current_frame_allocator(&r2);
    VERIFY(std::pmr::get_current_frame_allocator() == &r2);
  }
  VERIFY(std::pmr::get_current_frame_allocator() == &r1);

  // Explicit restore() is idempotent and lets later writes persist past dtor.
  {
    std::pmr::frame_allocator_guard g(&r2);
    VERIFY(std::pmr::get_current_frame_allocator() == &r2);
    g.restore();
    VERIFY(std::pmr::get_current_frame_allocator() == &r1);
    std::pmr::set_current_frame_allocator(&r3);
    g.restore();
    VERIFY(std::pmr::get_current_frame_allocator() == &r3);
  }
  VERIFY(std::pmr::get_current_frame_allocator() == &r3);
}

void
test_exception_unwind()
{
  dummy_resource r1, r2;
  std::pmr::frame_allocator_guard outer(&r1);
  try
    {
      std::pmr::frame_allocator_guard inner(&r2);
      VERIFY(std::pmr::get_current_frame_allocator() == &r2);
      throw 42;
    }
  catch (int)
    {
      VERIFY(std::pmr::get_current_frame_allocator() == &r1);
    }
}

void
test_thread_isolation()
{
#ifdef _GLIBCXX_HAS_GTHREADS
  dummy_resource main_r, worker_r;
  std::pmr::frame_allocator_guard main_g(&main_r);

  std::pmr::memory_resource* seen_initial = &main_r;
  std::pmr::memory_resource* seen_set = nullptr;
  std::pmr::memory_resource* seen_after = &main_r;

  std::thread t([&] {
    seen_initial = std::pmr::get_current_frame_allocator();
    {
      std::pmr::frame_allocator_guard wg(&worker_r);
      seen_set = std::pmr::get_current_frame_allocator();
    }
    seen_after = std::pmr::get_current_frame_allocator();
  });
  t.join();

  VERIFY(seen_initial == nullptr);
  VERIFY(seen_set == &worker_r);
  VERIFY(seen_after == nullptr);
  VERIFY(std::pmr::get_current_frame_allocator() == &main_r);
#endif
}

int
main()
{
  test_basic_get_set();
  test_guard_scoping();
  test_default_guard_and_restore();
  test_exception_unwind();
  test_thread_isolation();
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
}
