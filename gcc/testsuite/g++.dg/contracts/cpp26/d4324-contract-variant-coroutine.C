// D4324, QoI: with -fcontract-variant-mangling, an inline coroutine whose
// body has a contract_assert is a variant: its ramp function gets the
// variant symbol.  Its actor and destroy functions, which hold the body
// (and the check), are local to the translation unit, so need none.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-variant-mangling -fcontract-evaluation-semantic=observe -O0" }

#include <coroutine>

struct task
{
  struct promise_type
  {
    task get_return_object () { return {}; }
    std::suspend_never initial_suspend () noexcept { return {}; }
    std::suspend_never final_suspend () noexcept { return {}; }
    void return_void () {}
    void unhandled_exception () {}
  };
};

[[gnu::noinline]] inline task co (int x) { contract_assert (x > 0); co_return; }
void use (int x) { co (x); }

// { dg-final { scan-assembler {_Z2coi\.contract_[0-9a-f]{16}:} } }
// { dg-final { scan-assembler-not {\.weak\s+_Z2coi:} } }
// { dg-final { scan-assembler {_Z2coP12_Z2coi\.Frame\.actor:} } }
// { dg-final { scan-assembler-not {\.(weak|globl)\s+_Z2coP12_Z2coi\.Frame\.actor} } }
// { dg-final { scan-assembler-not {\.(weak|globl)\s+_Z2coP12_Z2coi\.Frame\.destroy} } }
