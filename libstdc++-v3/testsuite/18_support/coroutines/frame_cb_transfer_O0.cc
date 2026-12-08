// { dg-do run { target c++20 } }
// { dg-additional-options "-O0" }

// frame_cb_transfer_target's must-tail call must compile and work without
// optimization.  (Stack depth is not checked here: at -O0 GCC's own
// symmetric transfer, used on the way into the bridge, is not a tail call.)

#include <coroutine>
#include <testsuite_hooks.h>

struct hop : std::frame_cb
{
  std::coroutine_handle<> next;
  int hops = 0;

  static std::coroutine_handle<> on_resume(std::frame_cb* p)
  {
    auto* self = static_cast<hop*>(p);
    ++self->hops;
    return self->next;
  }

  static void on_destroy(std::frame_cb*) noexcept { }

  hop() : std::frame_cb(std::frame_cb_transfer_target<&on_resume, &on_destroy>{})
  { }
};

int
main()
{
  // a -> b -> noop: resuming a runs both callbacks, then returns here.
  hop a, b;
  b.next = std::noop_coroutine();
  a.next = b.handle();
  a.handle().resume();
  VERIFY( a.hops == 1 && b.hops == 1 );
  a.handle().destroy();
  b.handle().destroy();
}
