// { dg-do compile { target c++20 } }

// D4126 (P4126R2) std::frame_cb: rejected uses.

#include <coroutine>

void r(std::frame_cb*) { }
void d(std::frame_cb*) noexcept { }
void d_throwing(std::frame_cb*) { }

// Null callbacks are rejected by frame_cb_target's constraint.
std::frame_cb_target<nullptr, &d> null_resume; // { dg-error "constraint|template constraint failure" }
std::frame_cb_target<&r, nullptr> null_destroy; // { dg-error "constraint|template constraint failure" }

std::coroutine_handle<> rt(std::frame_cb*) { return std::noop_coroutine(); }
std::frame_cb_transfer_target<nullptr, &d> null_transfer_resume; // { dg-error "constraint|template constraint failure" }
std::frame_cb_transfer_target<&rt, nullptr> null_transfer_destroy; // { dg-error "constraint|template constraint failure" }

// Destroy must be noexcept.
std::frame_cb_target<&r, &d_throwing> throwing_destroy; // { dg-error "could not convert|conversion" }

struct derived : std::frame_cb // { dg-error "use of deleted function" }
{
  derived() : std::frame_cb(std::frame_cb_target<&r, &d>{}) { }
};

void
f(derived& x, std::frame_cb* p)
{
  derived copy(x); // { dg-error "deleted" }
  delete p; // { dg-error "protected" }
}

// { dg-prune-output "in requirements" }
// { dg-prune-output "note:" }
