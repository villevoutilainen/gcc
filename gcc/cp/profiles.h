/* Declarations for the P3589 Profiles framework, for the C++ front end.
   Copyright (C) 2026 Free Software Foundation, Inc.

This file is part of GCC.

GCC is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 3, or (at your option)
any later version.

GCC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GCC; see the file COPYING3.  If not see
<http://www.gnu.org/licenses/>.  */

#ifndef GCC_CP_PROFILES_H
#define GCC_CP_PROFILES_H

/* Called by cp_parser_declaration (parser.cc) the moment it commits to
   parsing anything other than an empty-declaration -- see that
   function's own call site for why this single spot is a sound,
   unified chokepoint for "has any non-empty declaration happened yet
   in this translation unit", covering every top-level and
   namespace-scope declaration kind by construction, not by an
   incomplete per-kind audit.  */
extern void profiles_note_nonempty_declaration (void);
extern void profiles_reset_nonempty_declaration (void);

extern unsigned profiles_get_enforced_mask (void);
extern void profiles_inherit_enforced_mask (unsigned);
extern void profiles_handle_module_decl_attrs (tree, location_t);
extern void profiles_check_import_attrs (tree, unsigned, const char *,
					 location_t);

/* Locking discipline for std::concurrency(locking: D).  */
enum profiles_locking_discipline
{
  PLD_HIERARCHY = 0,
  PLD_SINGLE,
  PLD_ONE_AT_A_TIME,
  PLD_PARTITIONED,
  PLD_DYNAMIC,
  PLD_NONE
};

extern profiles_locking_discipline profiles_get_locking_discipline (void);
extern tree profiles_concurrency_fn_attr (tree fndecl, const char *name);
extern bool profiles_concurrency_param_attr_p (tree fndecl, unsigned pos,
					       const char *name,
					       tree *args_out = NULL);
extern bool profiles_concurrency_synchronized_p (tree type);
extern bool profiles_concurrency_mutex_type_p (tree type);
extern void profiles_concurrency_note_var_decl (tree decl);
extern void profiles_concurrency_check_class (tree type);
extern void profiles_concurrency_check_at_eof (void);
extern void profiles_concurrency_note_call (tree call);

/* Called by cp_parser_declaration in place of the bare "attribute
   ignored" warning empty-declarations previously got unconditionally.
   Gives the attribute-specifier-seq of an empty-declaration a real
   semantic dispatch point, matching what the standard actually says
   ("the attribute-specifier-seq appertains to the empty-declaration")
   -- currently only profiles::enforce is recognized; anything else
   still falls back to the same generic warning as before.  */
extern void cp_finish_empty_declaration (location_t, tree);

/* Called by warn_misplaced_attr_for_class_type (decl.cc) before it
   gives its own generic "attribute ignored" warning: if ATTRS (the
   actual misplaced attribute-specifier-seq) contains a profiles::
   enforce or profiles::exempt entry, gives the same clear "only
   appertains to its own, standalone declaration" error decl_
   attributes gives for every other misattachment shape instead, and
   returns true.  */
extern bool profiles_diagnose_misplaced_enforce_or_exempt (location_t loc,
							    tree attrs);

/* The one place the "you used profiles::enforce/exempt wrong" message
   text lives -- shared by profiles_diagnose_misplaced_enforce_or_
   exempt above and handle_profiles_declaration_only_attribute
   (tree.cc, the decl_attributes-table handler for these same two
   names), so the two call sites can never drift apart.  NAME is the
   misused attribute's own identifier ("enforce" or "exempt").  */
extern void profiles_error_declaration_only_attribute (location_t loc,
							tree name);

/* True if the named profile (e.g. "std::init") is enforced -- active,
   with violations reported as hard errors -- for this translation
   unit.  Covers both an in-source [[profiles::enforce(name)]] and
   -fprofiles-enforce=name; unchanged in meaning from before -fprofiles-
   warning= existed, and every existing call site that already meant
   "is this a hard error" needs no changes.  */
extern bool profiles_enforced_p (const char *);

/* True if the named profile is active for this translation unit with
   violations reported as WARNINGS -- i.e. named by -fprofiles-warning=
   and NOT also enforced (an explicit enforce request, from either
   source, always wins over a mere warning request; resolved live here
   rather than by eagerly clearing bits when they're set, so this is
   correct regardless of the order -fprofiles-enforce=/-fprofiles-
   warning=/an in-source [[profiles::enforce]] are processed in).  */
extern bool profiles_warned_p (const char *);

/* True if the named profile should be CHECKED AT ALL for this
   translation unit, at either severity -- profiles_enforced_p (name)
   || profiles_warned_p (name).  Every existing call site that used
   profiles_enforced_p purely to decide "should this check run" (the
   overwhelming majority, before -fprofiles-warning= existed, since
   there was only one severity) needs to use this instead; only a site
   that specifically needs to know whether a violation is an error
   should still call profiles_enforced_p directly -- in practice, that
   is now profiles_diagnostic_at's own job, not any individual call
   site's.  */
extern bool profiles_active_p (const char *);

/* std::init: source-level assignments to a subobject, recorded during
   gimplification (cp-gimplify.cc).  */
extern bool profiles_subobject_write_lhs_p (tree);
extern void profiles_forget_subobject_write_lhs (tree);

/* Report a profile violation, replacing a bare error_at(...) call at
   every one of this project's own diagnostic sites: emits GMSGID (a
   printf/GCC-diagnostic-style format string, exactly as error_at/
   warning_at accept) as a hard error if PROFILE is enforced for this
   translation unit, or as a real, individually-addressable warning
   (through that profile's own -Wprofiles-* flag, profiles_registry,
   profiles.cc) if PROFILE is merely warned. Callers keep their own
   existing activation/exemption gating (profiles_active_p, !profiles_
   header_exempt_p/!profiles_diagnostic_exempt_p, and -- where
   applicable -- (complain & tf_error)) exactly as before; this
   function only decides severity and emits, mirroring gcc/c/
   c-typeck.cc's own error_init, built the same way on emit_diagnostic_
   valist.  */
extern bool profiles_diagnostic_at (location_t, const char *,
				     const char *, ...)
  ATTRIBUTE_GCC_DIAG (3, 4);

/* Register the profile-checking GIMPLE passes (currently just the
   P4222 Initialization profile's) -- called once, early, the same way
   init_contracts (contracts.cc) registers D4324's own experimental
   GIMPLE engine.  Unlike that engine, registration itself is never
   gated on a command-line flag: a profile can be enabled from source
   (profiles::enforce) or, non-intrusively, from the command line
   (-fprofiles-enforce=, see profiles_process_command_line_
   enforcement just below), so registration stays unconditional and
   each pass's own gate () is what makes it a no-op when its profile
   isn't enforced by either means.  */
extern void init_profiles (void);

/* Apply every -fprofiles-enforce=name[,name...] occurrence
   (c-family/c-opts.cc's own deferred profiles_enforced_table) to
   profiles_enforced_mask, the same bit '[[profiles::enforce(name)]]'
   itself sets -- letting an unmodified translation unit be compiled
   under an enforced profile without adding that attribute to its
   source.  Called once, from cxx_init_decl_processing (decl.cc)
   right after init_profiles, before any parsing begins.  */
extern void profiles_process_command_line_enforcement (void);

/* Apply every -fprofiles-warning=name[,name...] occurrence
   (c-family/c-opts.cc's own deferred profiles_warned_table) to
   profiles_warned_mask -- the -fprofiles-warning= sibling of
   profiles_process_command_line_enforcement just above, called
   immediately after it from the same place (cxx_init_decl_processing,
   decl.cc), for the same "must be active from the TU's very first
   declaration onward" reason.  */
extern void profiles_process_command_line_warning (void);

/* Run both profile-checking GIMPLE passes on FNDECL's body right now,
   eagerly, rather than waiting for the normal end-of-compilation
   pipeline -- see the definition in profiles.cc for why (in short:
   that pipeline's own driver skips every function once the whole
   translation unit has any front-end error anywhere in it).  Called
   from expand_or_defer_fn (semantics.cc) once FNDECL's body is
   otherwise complete.  A cheap no-op unless std::init or
   std::invalidation is actually enforced.  */
extern void profiles_eager_check_function (tree fndecl);

/* Checks the functions profiles_eager_check_function queued, if the
   garbage collector may run at this point (function_depth 0); called
   from expand_or_defer_fn.  */
extern void profiles_eager_check_drain (void);

/* Called from finish_struct (class.cc) the moment TYPE is fully
   complete -- retries any FUNCTION_DECL whose own call into
   profiles_eager_check_function above was deferred because its
   DECL_CONTEXT was still an incomplete class/union at the time (a
   lambda's own call operator, reached before its closure type's
   captures are finalized, is the one case this is reachable for -- see
   profiles.cc's own comment for the crash this closes). A cheap no-op
   for every other class completion in the program.  */
extern void profiles_eager_check_type_complete (tree type);

/* Drains every vague-linkage function whose own eager check was
   deferred until genuine end-of-TU -- called from c_parse_final_
   cleanups (decl2.cc) right after at_eof is set to 3.  See profiles_
   eager_check_function_1's own comment (profiles.cc) for why a vague-
   linkage function specifically cannot be analyzed any earlier than
   this.  */
extern void profiles_eager_check_drain_at_eof (void);

/* True if DECL carries [[uninit]] or __attribute__((uninitialized)).  */
extern bool profiles_uninit_p (tree decl);

/* Strips both [[uninit]] and __attribute__((uninitialized)) from DECL's
   attribute list and returns the new list.  */
extern tree profiles_strip_uninit_attributes (tree decl);

/* Records that CTOR leaves FIELD neither in its mem-initializer list nor
   with a default member initializer, so the std::init member check is
   deferred to the GIMPLE pass, where CTOR's body can be examined
   (init-profile-gimple.cc, ip_check_deferred_member_initialization).  */
extern void profiles_defer_member_init_check (tree ctor, tree field);

/* Moves the members whose check was deferred for CTOR into OUT.  True if
   there were any.  */
extern bool profiles_take_deferred_member_init_checks (tree ctor,
						       vec<tree> *out);

/* True if DECL (a PARM_DECL or VAR_DECL of pointer or reference type)
   is flavored "points to [[uninit]] memory" -- carries
   [[ref_to_uninit]] directly, or [[must_init]], which implies it
   (P4222 S9.3: "[[must_init]] implies [[ref_to_uninit]]").  Shared
   between the front-end declaration-time check (decl.cc) and the
   GIMPLE-level call-site/dominance checker (init-profile-gimple.cc), so
   both sides agree on exactly one definition of "uninit-flavored" --
   this function itself never inspects DECL's type at all (a pure
   attribute-presence check), so it already worked for a reference the
   moment tree.cc's attribute handlers started accepting one; only they
   ever actually gated on POINTER_TYPE.  */
extern bool profiles_uninit_pointee_p (tree decl);

/* True if FNDECL's parameter at 1-based POSITION carries
   [[ref_to_uninit]] or [[must_init]] -- consults the synthesized
   function-level "profiles_uninit_flavor" marker (grokfndecl, decl.cc)
   rather than the PARM_DECL directly, so this still answers correctly
   even when FNDECL is only declared, never defined, in this
   translation unit (see that marker's own comment for why a direct
   PARM_DECL lookup can't be trusted to survive that case).  If
   MUST_INIT_ONLY, only a [[must_init]] parameter at that position
   counts -- used by the caller-side postcondition check ("does this
   call establish the argument as now-initialized"), which a plain
   [[ref_to_uninit]] parameter does not.  */
extern bool profiles_uninit_flavor_at_position_p (tree fndecl,
						   unsigned position,
						   bool must_init_only);

/* P3589, Phase 5: true if LOC is exempt from PROFILE_NAME (e.g.
   "std::init"). Three independent sources of exemption:

   1. LOC is in a system header (in_system_header_at) -- automatic,
      unconditional, no declaration needed. This is what makes
      '#include <vector>' (or any other unannotated standard-library
      header) usable at all under an enforced profile today, ahead of
      the standard library itself being annotated.

   2. LOC falls within a '[[profiles::suppress(profile)]]' attached to
      the enclosing declaration -- see profiles_register_suppression's
      own comment for how that range gets established and what
      "enclosing" means precisely.

   3. LOC's own file, OR ANY FILE ON ITS #include CHAIN UP TO THE MAIN
      FILE, was named by an explicit
      '[[profiles::exempt(profile, angle_header: "NAME")]]' /
      quote_header: with a matching angle/quote-ness -- for user code
      the profile can't yet be made to accept, or a non-system
      third-party header. Transitive the same way (1) is: exempting
      "vector" exempts LOC whether LOC's own file is <vector> itself
      or anything <vector> transitively #includes.

   Every diagnostic site across this project's own profile checkers
   (decl.cc, tree.cc's attribute handlers, init.cc, init-profile-
   gimple.cc) is expected to consult this before actually emitting,
   the same "always check, never skip" discipline profiles_enforced_p
   itself already has -- consult profiles.cc's own profiles_handle_
   exempt_attribute for why explicit exemptions are only resolvable
   via libcpp's cpp_get_include_spelling, not from line_map_ordinary
   alone.  */
extern bool profiles_header_exempt_p (location_t loc, const char *profile_name);

/* The GIMPLE-level checkers' (init-profile-gimple.cc, invalidation-
   profile-gimple.cc) own counterpart to profiles_header_exempt_p above
   -- not a fourth, independent exemption source, but a more robust way
   of checking source (1) (system header) specifically for a GIMPLE
   diagnostic, whose own triggering statement's location can be
   missing/synthetic (an optimizer-merged or otherwise unattributed
   block -- confirmed directly: a template instantiation's own body can
   have a real statement with no valid location at all, even while
   every OTHER statement in that same function correctly carries the
   template's own header-based locations) in a way a front-end
   declaration's own location never is.  FNDECL is the enclosing
   function being checked (its own DECL_SOURCE_LOCATION, unlike a
   specific statement's, is never subject to that degradation, and --
   this is the key guarantee this function relies on -- a function
   TEMPLATE's own instantiations keep DECL_SOURCE_LOCATION at the
   template PATTERN's own definition site, not the instantiation point,
   so a function whose template was written in an exempted header is
   itself exempt via this fallback, regardless of which specific
   per-statement location a given diagnostic would otherwise have
   used). Checks LOC first (the precise, common case), falling back to
   FNDECL's own location only if that fails -- this can only WIDEN
   exemption coverage versus calling profiles_header_exempt_p (loc, ...)
   directly, never narrow it.  */
extern bool profiles_diagnostic_exempt_p (location_t loc, tree fndecl,
					   const char *profile_name);

/* P3589: register that PROFILE_NAME's (e.g. "std::init") diagnostics
   are suppressed for the source range [START, END] -- the real
   semantic effect of '[[profiles::suppress(profile)]]' attached to an
   ordinary declaration OR STATEMENT (the paper's own wording grants
   both equally: "The dominion of a profile-suppression attribute is
   the sequence of tokens starting after the attribute extending till
   the last token of the declaration or statement to which the
   attribute appertains"). Called from cp_finish_decl (decl.cc, for a
   declaration -- tree.cc's own handle_profiles_suppress_attribute is
   what lets the attribute survive parsing onto DECL_ATTRIBUTES in the
   first place, unlike profiles::enforce/exempt) or cp_parser_statement
   (parser.cc, for an ordinary statement) once the declaration/
   statement carrying the attribute is fully parsed and its own extent
   is therefore known: START is the declaration's own DECL_SOURCE_
   LOCATION (or the statement's own first-token location), END is
   input_location at that point (just past the trailing ';', the
   earliest point either caller can be reached). Diagnoses an
   unrecognized PROFILE_NAME at START, matching profiles_handle_exempt_
   attribute's own "unknown profile" error for the identical situation
   -- the attribute's own parse accepts an arbitrary dotted identifier
   without validating it, so this is the first point that can.
   RULE_NAME is the optional 'rule: "..."' argument naming a single
   sub-rule to suppress instead of the whole profile, or NULL if none
   was given; since no profile currently registers any sub-rules, a
   non-NULL RULE_NAME is unconditionally diagnosed as unknown at
   START (profiles_valid_subrule_p, profiles.cc).  */
extern void profiles_register_suppression (const char *profile_name,
					    const char *rule_name,
					    location_t start, location_t end);

/* Shared implementation for both call sites above: walk every
   '[[profiles::suppress(profile)]]' found directly in ATTRS (a
   DECL_ATTRIBUTES list or a parsed statement attribute-specifier-seq)
   and register [START, END] as suppressed for each one's named
   profile via profiles_register_suppression.  Does not strip the
   found attributes back out of ATTRS -- callers that need that (e.g.
   cp_parser_statement, so its own generic "attribute ignored" warning
   doesn't also fire for an attribute this already gave real meaning
   to) do so themselves with remove_attribute, same as this file's own
   handling of [[fallthrough]]/[[assume]].  */
extern void profiles_process_suppress_attributes (tree attrs,
						   location_t start,
						   location_t end);

/* P3589: a function-DEFINITION's own suppress attribute needs to cover
   diagnostics raised on its own local declarations while its body is
   still being parsed (cp_finish_decl's own "not initialized and not
   marked [[uninit]]" check chief among them) -- diagnostics that fire
   well before finish_function, the only point a plain profiles_
   process_suppress_attributes call could otherwise register the
   range from. Call this from start_preparsed_function (decl.cc),
   before FNDECL's body is parsed, to open an unbounded suppression
   range per suppress attribute found on FNDECL's own DECL_ATTRIBUTES
   -- validating (unknown profile / bad sub-rule) right away, at
   FNDECL's own DECL_SOURCE_LOCATION, exactly where profiles_register_
   suppression already would. Paired with profiles_close_function_
   suppressions below, which every call to this one requires calling
   exactly once, later, once FNDECL's own END is known.  */
extern void profiles_open_suppress_attributes (tree attrs, location_t start);
extern void profiles_open_function_suppressions (tree fndecl);
extern bool profiles_decl_suppressed_p (tree decl, const char *profile_name);

/* The other half of profiles_open_function_suppressions above -- call
   from finish_function (decl.cc) once the function's own body is
   fully parsed, with END (input_location at that point) now known.
   Closes out the innermost still-open frame (matching however
   function bodies themselves are currently nested -- a lambda's own
   operator() body, parsed to completion, closes before its enclosing
   function's own body does), replacing each of its entries' placeholder
   END with the real one.  */
extern void profiles_close_function_suppressions (location_t end);

/* P3446R0/P4296R0, Phase 7a: true if EXP (an expression, taken
   verbatim from the delete-expression's own operand in decl2.cc's
   delete_sanity) resolves to a declaration carrying [[owning_ptr]].
   See profiles.cc's own definition for exactly how much of EXP's
   shape this can see through -- including a bare FUNCTION_DECL, used
   to answer "is this function's own return owner-flavored".  */
extern bool profiles_owning_ptr_p (tree exp);

/* P3446R0/P4296R0: true if EXP (same context as profiles_owning_ptr_p
   above -- a delete-expression's own operand, at AST/semantic-
   analysis time, before GIMPLE exists) is, after stripping the same
   location-wrapper/conversion layers, a call to std::as_owner -- the
   manual escape hatch letting a function that only received a plain,
   non-owner-marked pointer (typically because it must be callable
   indirectly, e.g. through std::apply/std::invoke or a function
   pointer -- see invalidation-profile-gimple.cc's own top comment on
   why such calls are otherwise invisible to this checker) still
   legally delete it, by asserting -- without proof -- that the value
   is genuinely owner-worthy.  Consulted alongside profiles_owning_
   ptr_p at delete_sanity's own Negative-Baseline gate (decl2.cc);
   ip_owner_fresh_source_call_p (invalidation-profile-gimple.cc) is
   the GIMPLE-level analogue keeping the SAME recognition consistent
   for tracked-binding purposes further down the pipeline -- the two
   must not drift apart, matching this project's existing "fresh
   source" vocabulary shared between profiles_owning_ptr_p and that
   function.  */
extern bool profiles_as_owner_call_p (tree exp);

/* P3446R0/P4296R0: true if FNDECL's parameter at 1-based POSITION
   carries [[owning_ptr]]/[[owner]] -- consults the synthesized
   function-level "profiles_owning_flavor" marker (grokfndecl,
   decl.cc), the same "still correct for a declared-but-undefined
   callee" pattern profiles_uninit_flavor_at_position_p/profiles_not_
   invalidating_at_position_p both already use.  */
extern bool profiles_owning_ptr_at_position_p (tree fndecl,
						unsigned position);

/* P3446R0, Phase 7b: true if FNDECL (a non-static member function)
   carries [[not_invalidating]] -- see invalidation-profile-gimple.cc's
   own ip_mutating_call_p for the single call site.  */
extern bool profiles_not_invalidating_p (tree fndecl);

/* P3446R0: true if FNDECL's parameter at 1-based POSITION carries
   [[not_invalidating]] -- consults the synthesized function-level
   "profiles_not_invalidating_flavor" marker (grokfndecl, decl.cc),
   the free-function analogue of profiles_not_invalidating_p above;
   see that marker's own comment (tree.cc's handle_not_invalidating_
   attribute) for why a direct PARM_DECL lookup can't be trusted to
   survive a declared-but-never-defined function.  */
extern bool profiles_not_invalidating_at_position_p (tree fndecl,
						      unsigned position);

extern void profiles_record_explicit_dtor_loc (location_t loc);
extern bool profiles_explicit_dtor_loc_p (location_t loc);

#endif /* ! GCC_CP_PROFILES_H */
