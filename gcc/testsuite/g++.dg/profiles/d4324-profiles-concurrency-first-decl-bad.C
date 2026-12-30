// { dg-do compile { target c++20 } }
// Paper E §4: concurrency attributes on functions and parameters must appear
// on the first declaration in a translation unit.

[[profiles::enforce(std::concurrency)]];
[[profiles::exempt(std::concurrency, angle_header: "mutex")]];

#include <mutex>

std::mutex g_m;

// Parameter attributes added after first declaration.
void f1 (int &x);
void f1 (int &x [[confined]]); // { dg-error "not specified for parameter 'x' on the first declaration" }

void f2 (int &x);
void f2 (int &x [[cross_thread]]); // { dg-error "not specified for parameter 'x' on the first declaration" }

void f3 (int &x);
void f3 (int &x [[exclusive]]); // { dg-error "not specified for parameter 'x' on the first declaration" }

// Function attributes added after first declaration.
void f4 ();
void f4 () [[lockless]]; // { dg-error "but its first declaration was not" }

void f5 ();
void f5 () [[lock_free]]; // { dg-error "but its first declaration was not" }

void f6 ();
void f6 () [[requires_lock(g_m)]]; // { dg-error "but its first declaration was not" }

// Matching first declaration + redeclaration is OK.
void ok_fn (int &x [[confined]]) [[lockless]];
void ok_fn (int &x [[confined]]) [[lockless]] { (void) x; }
