// { dg-do compile { target c++17 } }

[[profiles::require(std::init)]]; // { dg-error "only appear on a module import" }
[[profiles::require(std::init)]] int x = 0; // { dg-error "only appear on a module import" }
