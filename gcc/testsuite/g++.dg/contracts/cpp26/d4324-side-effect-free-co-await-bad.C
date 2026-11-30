// D4324: a co_await-expression hands control and state to the outside:
// not permitted in a side_effect_free function, nor a conveyor one.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-fcontracts -fcontract-control-objects" }
// { dg-skip-if "requires hosted libstdc++ for stdc++exp" { ! hostedlib } }
#include <coroutine>

struct task
{
  struct promise_type
  {
    task get_return_object () { return {}; }
    std::suspend_never initial_suspend () noexcept { return {}; }
    std::suspend_never final_suspend () noexcept { return {}; }
    void return_void () { }
    void unhandled_exception () { }
  };
};

task s () side_effect_free { co_await std::suspend_never {}; } // { dg-error "'co_await'-expression not permitted in a side_effect_free function or predicate" }
task c () conveyor { co_await std::suspend_never {}; } // { dg-error "'co_await'-expression not permitted in a conveyor function or predicate" }
