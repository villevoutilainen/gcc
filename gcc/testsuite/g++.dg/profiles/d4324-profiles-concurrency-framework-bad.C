// { dg-do compile { target c++20 } }

[[profiles::enforce(std::concurrency(locking: bogus))]]; // { dg-error "unknown locking discipline" }

void bad_acq () [[acquires(bogus)]]; // { dg-error "unknown guard guarantee" }
thread_local int bad_sync [[synchronized]] = 0; // { dg-error "only applies to class types" }
thread_local int bad_cross [[cross_thread]] = 0; // { dg-error "only applies to function parameters" }
