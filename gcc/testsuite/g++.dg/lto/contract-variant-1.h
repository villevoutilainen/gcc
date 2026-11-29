// Shared by contract-variant-1_*.C: vague-linkage functions whose code
// depends on the contract evaluation semantic, kept out of line.
[[gnu::noinline]] inline int counter () { static int n; return ++n; }
[[gnu::noinline]] inline int f (int x) { counter (); contract_assert (x > 0); return x; }
// No assertion of its own: its code differs only by the f it calls.
[[gnu::noinline]] inline int g (int x) { return f (x) + 1; }
template<class T> [[gnu::noinline]] T tf (T x) { contract_assert (x > 0); return x; }
// No key function: the vtable is emitted with vague linkage too.
struct B { virtual int v (int x) { contract_assert (x > 0); return x; } virtual ~B () = default; };
[[gnu::noinline]] inline int callv (B &b, int x) { return b.v (x); }

inline int all (int x) { B b; return f (x) + g (x) + tf (x) + callv (b, x); }

int via_default (int);
int via_ignore (int);
int via_observe (int);
