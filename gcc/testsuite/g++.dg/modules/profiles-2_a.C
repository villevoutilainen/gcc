// { dg-additional-options "-fmodules-ts" }
// Module enforcing no profiles.

export module profiles_2;
// { dg-module-cmi "profiles_2" }

export int f () { return 42; }
