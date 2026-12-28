// { dg-additional-options "-fmodules-ts" }
// P3589: export module with [[profiles::enforce(...)]] records enforcement in
// the BMI so implementation units inherit it and importers can verify it with
// [[profiles::require(...)]].

export module profiles_1 [[profiles::enforce(std::invalidation)]];
// { dg-module-cmi "profiles_1" }

export int *safe_id (int *p) { return p; }
export int *impl_bad ();
