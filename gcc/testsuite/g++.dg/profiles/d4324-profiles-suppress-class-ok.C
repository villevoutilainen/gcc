// { dg-do compile { target c++17 } }

[[profiles::enforce(std::init)]];
[[profiles::enforce(std::invalidation)]];

#include <type_traits>

struct Str
{
  char *p = nullptr;
  Str ();
  Str (const Str &);
  Str &operator= (const Str &);
  ~Str ();
};

// Rule-of-0 aggregate with compiler-synthesized copy-assignment operator.
struct [[profiles::suppress(std::invalidation)]] RuleOfZeroPair
{
  Str first;
  Str second;
};

// Rule-of-0 aggregate with uninitialized scalar fields (synthesized default ctor).
struct [[profiles::suppress(std::init)]] RuleOfZeroUninit
{
  int a;
  int b;
};

// Class template with synthesized copy-assignment operator.
template <typename K, typename V>
struct [[profiles::suppress(std::invalidation)]] RuleOfZeroNode
{
  K key;
  V value;
};

static_assert (std::is_aggregate_v<RuleOfZeroPair>);
static_assert (std::is_aggregate_v<RuleOfZeroUninit>);
static_assert (std::is_aggregate_v<RuleOfZeroNode<Str, Str>>);

[[profiles::suppress(std::invalidation)]]
[[profiles::suppress(std::init)]]
void
trigger_synthesized_members (RuleOfZeroPair &out, const RuleOfZeroPair &in,
			     RuleOfZeroNode<Str, Str> &n1,
			     const RuleOfZeroNode<Str, Str> &n2)
{
  out = in;
  n1 = n2;
  RuleOfZeroUninit u;
  (void) u;
}
