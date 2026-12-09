// { dg-do run { target c++20 } }
// { dg-additional-options "-O2 -pthread" { target pthread } }
// { dg-require-effective-target pthread }

// P4506R0 end-to-end C++20 coroutine test: call-time frame allocation,
// footer-based cross-thread deallocation, and per-thread slot isolation
// across suspension points under -O2.

#include <atomic>
#include <coroutine>
#include <cstddef>
#include <cstring>
#include <exception>
#include <memory_resource>
#include <thread>
#include <utility>
#include <testsuite_hooks.h>

struct counting_resource final : std::pmr::memory_resource
{
  std::atomic<int> allocs{0};
  std::atomic<int> deallocs{0};
  std::atomic<std::size_t> live_bytes{0};

  void* do_allocate(std::size_t n, std::size_t a) override
  {
    allocs.fetch_add(1, std::memory_order_relaxed);
    live_bytes.fetch_add(n, std::memory_order_relaxed);
    return std::pmr::new_delete_resource()->allocate(n, a);
  }

  void do_deallocate(void* p, std::size_t n, std::size_t a) override
  {
    deallocs.fetch_add(1, std::memory_order_relaxed);
    live_bytes.fetch_sub(n, std::memory_order_relaxed);
    std::pmr::new_delete_resource()->deallocate(p, n, a);
  }

  bool do_is_equal(const std::pmr::memory_resource& o) const noexcept override
  { return this == &o; }
};

template<typename T>
struct task
{
  struct promise_type
  {
    T value{};
    std::coroutine_handle<> continuation = std::noop_coroutine();

    static void* operator new(std::size_t size)
    {
      auto* mr = std::pmr::get_current_frame_allocator();
      if (!mr)
	mr = std::pmr::get_default_resource();
      auto total = size + sizeof(std::pmr::memory_resource*);
      void* raw = mr->allocate(total, alignof(std::max_align_t));
      std::memcpy(static_cast<char*>(raw) + size, &mr, sizeof(mr));
      return raw;
    }

    static void operator delete(void* ptr, std::size_t size) noexcept
    {
      std::pmr::memory_resource* mr = nullptr;
      std::memcpy(&mr, static_cast<char*>(ptr) + size, sizeof(mr));
      mr->deallocate(ptr, size + sizeof(std::pmr::memory_resource*),
		     alignof(std::max_align_t));
    }

    task get_return_object()
    { return task{std::coroutine_handle<promise_type>::from_promise(*this)}; }

    std::suspend_always initial_suspend() noexcept { return {}; }

    struct final_awaiter
    {
      bool await_ready() noexcept { return false; }
      std::coroutine_handle<>
      await_suspend(std::coroutine_handle<promise_type> h) noexcept
      { return h.promise().continuation; }
      void await_resume() noexcept {}
    };

    final_awaiter final_suspend() noexcept { return {}; }
    void return_value(T v) { value = std::move(v); }
    void unhandled_exception() { std::terminate(); }
  };

  std::coroutine_handle<promise_type> h;

  explicit task(std::coroutine_handle<promise_type> handle) : h(handle) {}
  task(task&& o) noexcept : h(std::exchange(o.h, {})) {}
  task& operator=(task&&) = delete;
  ~task()
  {
    if (h)
      h.destroy();
  }

  bool await_ready() const noexcept { return false; }
  std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept
  {
    h.promise().continuation = caller;
    return h;
  }
  T await_resume() { return std::move(h.promise().value); }
};

struct switch_to_worker
{
  std::thread* worker;
  bool await_ready() noexcept { return false; }
  void await_suspend(std::coroutine_handle<> h)
  {
    *worker = std::thread([h] {
      std::pmr::frame_allocator_guard resume_guard;
      h.resume();
    });
  }
  void await_resume() noexcept {}
};

task<int>
leaf(int x)
{
  co_return x * 2;
}

task<int>
parent_with_guard(std::pmr::memory_resource* child_mr, int x)
{
  std::pmr::frame_allocator_guard guard(child_mr);
  auto t = leaf(x);
  guard.restore();
  co_return co_await t;
}

task<int>
cross_thread_coro(std::thread* worker,
		  std::pmr::memory_resource* worker_child_mr,
		  std::pmr::memory_resource** seen_on_worker)
{
  co_await switch_to_worker{worker};
  *seen_on_worker = std::pmr::get_current_frame_allocator();

  std::pmr::frame_allocator_guard guard(worker_child_mr);
  auto child = leaf(21);
  guard.restore();
  int v = co_await child;
  // Intentionally mutate slot to verify worker's resume_guard restores it.
  std::pmr::set_current_frame_allocator(worker_child_mr);
  co_return v;
}

int
main()
{
  counting_resource r_parent, r_child, r_worker_child, r_default;
  auto* old_default = std::pmr::set_default_resource(&r_default);

  // 1. Default fallback when slot is nullptr.
  {
    auto t = leaf(5);
    t.h.resume();
    VERIFY(t.h.promise().value == 10);
  }
  VERIFY(r_default.allocs == 1);
  VERIFY(r_default.deallocs == 1);
  VERIFY(r_default.live_bytes == 0);

  // 2. Guarded parent & child using distinct allocators.
  {
    std::pmr::frame_allocator_guard g(&r_parent);
    auto t = parent_with_guard(&r_child, 7);
    g.restore();
    VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
    t.h.resume();
    VERIFY(t.h.promise().value == 14);
  }
  VERIFY(r_parent.allocs == 1 && r_parent.deallocs == 1 && r_parent.live_bytes == 0);
  VERIFY(r_child.allocs == 1 && r_child.deallocs == 1 && r_child.live_bytes == 0);

  // 3. Cross-thread suspension/resumption and cross-thread frame destruction.
  {
    std::thread worker;
    std::pmr::memory_resource* seen_on_worker = &r_parent;
    std::pmr::frame_allocator_guard g(&r_parent);
    auto t = cross_thread_coro(&worker, &r_worker_child, &seen_on_worker);
    t.h.resume();
    worker.join();
    VERIFY(seen_on_worker == nullptr);
    VERIFY(t.h.promise().value == 42);
    // Destroy frame on a third thread to exercise footer-based operator delete.
    auto handle = std::exchange(t.h, {});
    std::thread destroyer([handle] { handle.destroy(); });
    destroyer.join();
    VERIFY(std::pmr::get_current_frame_allocator() == &r_parent);
  }
  VERIFY(r_parent.allocs == 2 && r_parent.deallocs == 2 && r_parent.live_bytes == 0);
  VERIFY(r_worker_child.allocs == 1 && r_worker_child.deallocs == 1
	 && r_worker_child.live_bytes == 0);

  std::pmr::set_default_resource(old_default);
  VERIFY(std::pmr::get_current_frame_allocator() == nullptr);
}
