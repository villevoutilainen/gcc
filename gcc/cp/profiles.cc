/* P3589 Profiles framework, for the C++ front end.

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

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "target.h"
#include "function.h"
#include "basic-block.h"
#include "cp-tree.h"
#include "stringpool.h"
#include "diagnostic.h"
#include "attribs.h"
#include "context.h"
#include "tree-pass.h"
#include "pass_manager.h"
#include "input.h"
#include "c-family/c-pragma.h"
#include "cgraph.h"
#include "cfghooks.h"
#include "gimple.h"
#include "gimple-ssa.h"
#include "bitmap.h"
#include "profiles.h"

/* Defined in init-profile-gimple.cc.  */
extern gimple_opt_pass *make_pass_init_profile_gimple (gcc::context *ctxt);
/* Defined in invalidation-profile-gimple.cc.  */
extern gimple_opt_pass *make_pass_invalidation_profile_gimple (gcc::context *ctxt);
/* Defined in concurrency-profile-gimple.cc.  */
extern gimple_opt_pass *make_pass_concurrency_profile_gimple (gcc::context *ctxt);

/* A minimal, fixed table -- "std::init" (P4222) and "std::invalidation"
   (P3446/P4296), the informal names each profile is already known by
   (see the CppCon 2026 "Profiles" talk).  Grows into a real,
   open-ended, string-keyed table (matching e.g. gcc/opts.cc's own
   sanitizer_opts[] as a structural template) if a third profile ever
   needs more than a fixed handful of entries to justify the extra
   machinery.  */

struct profiles_registry_entry
{
  const char *name;
  unsigned bit;
  /* The -Wprofiles-* option (c-family/c.opt) violations of this
     profile are reported through when it is merely warned (-fprofiles-
     warning=), not enforced -- see profiles_diagnostic_at below.  */
  int warn_opt;
};

static constexpr profiles_registry_entry profiles_registry[] =
{
  { "std::init", 1u << 0, OPT_Wprofiles_init },
  { "std::invalidation", 1u << 1, OPT_Wprofiles_invalidation },
  { "std::concurrency", 1u << 2, OPT_Wprofiles_concurrency },
  { "std::sequential", 1u << 3, OPT_Wprofiles_sequential },
};

static unsigned
profiles_lookup (const char *name)
{
  for (const auto &entry : profiles_registry)
    if (strcmp (entry.name, name) == 0)
      return entry.bit;
  return 0;
}

/* NAME's own -Wprofiles-* option id, or -1 if NAME isn't registered
   (never expected in practice -- every call site validates NAME via
   profiles_lookup/profiles_active_p first).  */

static int
profiles_warn_opt (const char *name)
{
  for (const auto &entry : profiles_registry)
    if (strcmp (entry.name, name) == 0)
      return entry.warn_opt;
  return -1;
}

/* Which profiles are enforced, for the whole translation unit.  Sound
   for Increment 1 specifically because of the placement restriction
   profiles_handle_enforce_attribute enforces below: profiles::enforce
   must appear at global scope before any non-empty-declaration, so
   "enforced at all" and "enforced for the entire TU" coincide.  A
   module-declaration-scoped dominion (P3589's own more general model)
   is later work; nothing here assumes it won't need revisiting then.
   One bitmask per compilation, never reset: GCC only ever compiles one
   TU per process.  */
static unsigned profiles_enforced_mask;

/* Which profiles are merely WARNED (-fprofiles-warning=) for the
   whole translation unit -- same one-bitmask-per-compilation shape
   and rationale as profiles_enforced_mask above.  A bit set here for
   a profile ALSO set in profiles_enforced_mask has no effect:
   profiles_warned_p (below) explicitly excludes anything also
   enforced, live at query time, so an explicit enforce request always
   wins regardless of the order the two flags/the in-source attribute
   were processed in -- see profiles_warned_p's own comment
   (profiles.h) for why that's sound without needing to eagerly clear
   this bit anywhere.  */
static unsigned profiles_warned_mask;
static profiles_locking_discipline profiles_locking_disc = PLD_HIERARCHY;

profiles_locking_discipline
profiles_get_locking_discipline (void)
{
  return profiles_locking_disc;
}

/* Process optional (locking: D) or (threads: none) argument on std::concurrency.
   Returns true if (threads: none) converted enforcement to std::sequential.  */

static bool
profiles_apply_concurrency_arg (tree arg_pair, const char *pname,
				location_t loc)
{
  if (!arg_pair)
    return false;
  if (strcmp (pname, "std::concurrency") != 0)
    {
      error_at (loc, "profile %qs does not accept arguments", pname);
      return false;
    }
  const char *key = IDENTIFIER_POINTER (TREE_PURPOSE (arg_pair));
  const char *val = IDENTIFIER_POINTER (TREE_VALUE (arg_pair));
  if (strcmp (key, "threads") == 0)
    {
      if (strcmp (val, "none") == 0)
	{
	  profiles_enforced_mask |= profiles_lookup ("std::sequential");
	  return true;
	}
      error_at (loc, "unknown %<threads%> value %qs for %<std::concurrency%> "
		"(expected %<none%>)", val);
      return true;
    }
  if (strcmp (val, "hierarchy") == 0)
    profiles_locking_disc = PLD_HIERARCHY;
  else if (strcmp (val, "single") == 0)
    profiles_locking_disc = PLD_SINGLE;
  else if (strcmp (val, "one_at_a_time") == 0)
    profiles_locking_disc = PLD_ONE_AT_A_TIME;
  else if (strcmp (val, "partitioned") == 0)
    profiles_locking_disc = PLD_PARTITIONED;
  else if (strcmp (val, "dynamic") == 0)
    profiles_locking_disc = PLD_DYNAMIC;
  else if (strcmp (val, "none") == 0)
    profiles_locking_disc = PLD_NONE;
  else
    error_at (loc, "unknown locking discipline %qs for %<std::concurrency%>",
	      val);
  return false;
}

tree
profiles_concurrency_fn_attr (tree fndecl, const char *name)
{
  if (!fndecl || TREE_CODE (fndecl) != FUNCTION_DECL)
    return NULL_TREE;
  if (tree a = lookup_attribute (name, DECL_ATTRIBUTES (fndecl)))
    return a;
  if (TREE_TYPE (fndecl))
    if (tree a = lookup_attribute (name, TYPE_ATTRIBUTES (TREE_TYPE (fndecl))))
      return a;
  return NULL_TREE;
}

bool
profiles_concurrency_param_attr_p (tree fndecl, unsigned pos,
				   const char *name, tree *args_out)
{
  if (!fndecl || TREE_CODE (fndecl) != FUNCTION_DECL)
    return false;
  tree marker = lookup_attribute ("profiles_concurrency_param_attrs",
				  DECL_ATTRIBUTES (fndecl));
  if (!marker)
    return false;
  for (tree e = TREE_VALUE (marker); e; e = TREE_CHAIN (e))
    if (TREE_INT_CST_LOW (TREE_PURPOSE (e)) == pos)
      {
	tree entry = TREE_VALUE (e);
	if (entry && is_attribute_p (name, TREE_PURPOSE (entry)))
	  {
	    if (args_out)
	      *args_out = TREE_VALUE (entry);
	    return true;
	  }
      }
  return false;
}

bool
profiles_concurrency_synchronized_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  return CLASS_TYPE_P (type)
	 && lookup_attribute ("synchronized", TYPE_ATTRIBUTES (type)) != NULL_TREE;
}

bool
profiles_concurrency_mutex_type_p (tree type)
{
  if (!type)
    return false;
  type = TYPE_MAIN_VARIANT (type);
  return CLASS_TYPE_P (type)
	 && lookup_attribute ("mutex_type", TYPE_ATTRIBUTES (type)) != NULL_TREE;
}

/* True once cp_parser_declaration (parser.cc) has processed anything
   other than an empty-declaration.  See profiles_note_nonempty_
   declaration's own call site for why this is a sound, unified signal
   rather than a per-declaration-kind audit.  */
static bool profiles_seen_nonempty_declaration_p;

void
profiles_note_nonempty_declaration (void)
{
  profiles_seen_nonempty_declaration_p = true;
}

void
profiles_reset_nonempty_declaration (void)
{
  profiles_seen_nonempty_declaration_p = false;
}

unsigned
profiles_get_enforced_mask (void)
{
  return profiles_enforced_mask;
}

void
profiles_inherit_enforced_mask (unsigned mask)
{
  profiles_enforced_mask |= mask;
}

static void profiles_handle_exempt_attribute (tree, location_t);

void
profiles_handle_module_decl_attrs (tree attrs, location_t loc)
{
  for (tree a = attrs; a; a = TREE_CHAIN (a))
    {
      tree name = get_attribute_name (a);
      tree ns = get_attribute_namespace (a);
      if (ns != profiles_identifier)
	continue;
      if (is_attribute_p ("enforce", name))
	{
	  tree arg_list = TREE_VALUE (a);
	  if (arg_list == NULL_TREE || arg_list == error_mark_node)
	    continue;
	  const char *pname = IDENTIFIER_POINTER (TREE_VALUE (arg_list));
	  unsigned bit = profiles_lookup (pname);
	  if (!bit)
	    {
	      error_at (loc, "unknown profile %qs", pname);
	      continue;
	    }
	  if (!profiles_apply_concurrency_arg (TREE_CHAIN (arg_list), pname,
					       loc))
	    profiles_enforced_mask |= bit;
	}
      else if (is_attribute_p ("require", name))
	error_at (loc, "%<profiles::require%> may only appear on a module "
		  "import declaration");
      else if (is_attribute_p ("exempt", name))
	profiles_handle_exempt_attribute (a, loc);
    }
}

void
profiles_check_import_attrs (tree attrs, unsigned imported_mask,
			     const char *mod_name, location_t loc)
{
  for (tree a = attrs; a; a = TREE_CHAIN (a))
    {
      tree name = get_attribute_name (a);
      tree ns = get_attribute_namespace (a);
      if (ns != profiles_identifier)
	continue;
      if (is_attribute_p ("require", name))
	{
	  tree arg_list = TREE_VALUE (a);
	  if (arg_list == NULL_TREE || arg_list == error_mark_node)
	    continue;
	  const char *pname = IDENTIFIER_POINTER (TREE_VALUE (arg_list));
	  unsigned bit = profiles_lookup (pname);
	  if (!bit)
	    {
	      error_at (loc, "unknown profile %qs", pname);
	      continue;
	    }
	  if ((imported_mask & bit) == 0)
	    error_at (loc, "module %qs does not enforce profile %qs "
		      "required by %<profiles::require%>",
		      mod_name, pname);
	}
      else if (is_attribute_p ("enforce", name))
	error_at (loc, "%<profiles::enforce%> cannot appear on a module "
		  "import declaration");
    }
}

/* ATTR is a profiles::enforce attribute (TREE_VALUE (ATTR) is the
   single-element TREE_LIST cp_parser_profiles_attribute_args built,
   whose own TREE_VALUE is the profile-name IDENTIFIER_NODE -- see that
   function's own comment in parser.cc for the current, deliberately
   minimal grammar). Validates placement and registers the profile as
   enforced for the rest of the translation unit.  */

static void
profiles_handle_enforce_attribute (tree attr, location_t loc)
{
  tree arg_list = TREE_VALUE (attr);
  if (arg_list == NULL_TREE || arg_list == error_mark_node)
    /* Parse error already diagnosed by cp_parser_profiles_attribute_args.  */
    return;
  tree name_id = TREE_VALUE (arg_list);

  if (current_namespace != global_namespace)
    {
      error_at (loc, "%<profiles::enforce%> only allowed at global scope");
      return;
    }
  if (profiles_seen_nonempty_declaration_p)
    {
      error_at (loc, "%<profiles::enforce%> must appear before any "
		"declaration in the translation unit");
      return;
    }

  const char *name = IDENTIFIER_POINTER (name_id);
  unsigned bit = profiles_lookup (name);
  if (!bit)
    {
      error_at (loc, "unknown profile %qs", name);
      return;
    }
  if (!profiles_apply_concurrency_arg (TREE_CHAIN (arg_list), name, loc))
    profiles_enforced_mask |= bit;
}

/* True if the named profile is enforced for this translation unit.
   NAME matches profiles_registry's own spelling, e.g. "std::init".  */

bool
profiles_enforced_p (const char *name)
{
  unsigned bit = profiles_lookup (name);
  return bit != 0 && (profiles_enforced_mask & bit) != 0;
}

/* True if NAME is active at warning severity -- see profiles.h's own
   comment for why the exclusion of an also-enforced bit is resolved
   live, here, rather than eagerly.  */

bool
profiles_warned_p (const char *name)
{
  unsigned bit = profiles_lookup (name);
  return bit != 0 && (profiles_warned_mask & bit) != 0
	 && (profiles_enforced_mask & bit) == 0;
}

/* True if NAME should be checked at all, at either severity.  */

bool
profiles_active_p (const char *name)
{
  return profiles_enforced_p (name) || profiles_warned_p (name);
}

/* Report a profile violation -- the shared replacement for a bare
   error_at (...) call at every one of this project's own diagnostic
   sites, deciding severity from PROFILE's own state (profiles_
   enforced_p) rather than requiring each site to.  Built the same way
   gcc/c/c-typeck.cc's own error_init is: forward the caller's varargs
   through to emit_diagnostic_valist untouched, so %qD/%qE/%<...%>-
   style format-checking on GMSGID works identically to a direct
   error_at/warning_at call (see profiles.h's own ATTRIBUTE_GCC_DIAG
   tag on the declaration). -1 for the error case matches error_init's
   own convention -- no -W option exists for an unconditional error;
   PROFILE's own -Wprofiles-* option (profiles_warn_opt) is used for
   the warning case, which is what actually gives the user -Werror=/
   -Wno-error=/-Wno- control over these specific diagnostics, on top
   of the blanket promotion any plain, global -Werror already applies
   to every warning regardless of its own option.  */

bool
profiles_diagnostic_at (location_t loc, const char *profile,
			 const char *gmsgid, ...)
{
  /* Every report_diagnostic call must be inside a begin_group/end_
     group pair (diagnostics::context::report_diagnostic's own
     gcc_assert, context.cc) -- error_at/warning_at each open one of
     their own internally, but emit_diagnostic_valist, called directly
     as error_init/pedwarn_permerror_init do, does not; confirmed the
     hard way, via a real ICE at that exact assert, before this was
     added.  */
  auto_diagnostic_group d;
  va_list ap;
  va_start (ap, gmsgid);
  bool ret = profiles_enforced_p (profile)
    ? emit_diagnostic_valist (diagnostics::kind::error, loc, -1, gmsgid, &ap)
    : emit_diagnostic_valist (diagnostics::kind::warning, loc,
			       profiles_warn_opt (profile), gmsgid, &ap);
  va_end (ap);
  return ret;
}

/* Non-intrusive command-line enforcement: apply every profile name
   c-opts.cc's own handle_profiles_enforce_option split out of a
   -fprofiles-enforce=name[,name...] occurrence
   (profiles_enforced_table, c-family/c-common.h) directly to
   profiles_enforced_mask, the same bit '[[profiles::enforce(name)]]'
   itself would set -- letting an unmodified TU be compiled under an
   enforced profile without adding that attribute to its source at
   all. Called once, from cxx_init_decl_processing (decl.cc) right
   after init_profiles registers the GIMPLE passes, and so before any
   parsing has happened: unlike a contract group's evaluation
   semantic (looked up lazily, only when a contract in that group is
   actually checked), a profile has to be active from the TU's very
   first declaration onward, the same as if the equivalent attribute
   had appeared before it -- so this can't wait for first use the way
   handle_contract_group_semantics's own table is allowed to.  An
   unrecognized name is a plain error() (no source location makes
   sense for a command-line argument), matching handle_contract_
   group_semantics's own convention for the identical situation.  */

void
profiles_process_command_line_enforcement (void)
{
  for (unsigned i = 0; i < profiles_enforced_table.length (); ++i)
    {
      const char *name = profiles_enforced_table[i].name;
      unsigned bit = profiles_lookup (name);
      if (!bit)
	{
	  error ("unknown profile %qs in %<-fprofiles-enforce%>", name);
	  continue;
	}
      profiles_enforced_mask |= bit;
    }
}

/* The -fprofiles-warning= sibling of profiles_process_command_line_
   enforcement just above -- identical shape and rationale, applying
   profiles_warned_table (c-opts.cc's own handle_profiles_warning_
   option) to profiles_warned_mask instead.  Called immediately after
   the enforcement version, same call site (cxx_init_decl_processing,
   decl.cc); passing the SAME profile name to both -fprofiles-enforce=
   and -fprofiles-warning= needs no special handling here -- both bits
   simply get set, and profiles_warned_p's own live exclusion of an
   also-enforced bit means the net effect is silently "enforced",
   exactly the precedence this project's own command-line contract
   requires.  */

void
profiles_process_command_line_warning (void)
{
  for (unsigned i = 0; i < profiles_warned_table.length (); ++i)
    {
      const char *name = profiles_warned_table[i].name;
      unsigned bit = profiles_lookup (name);
      if (!bit)
	{
	  error ("unknown profile %qs in %<-fprofiles-warning%>", name);
	  continue;
	}
      profiles_warned_mask |= bit;
    }
}

/* P3589, Phase 5: registered exemptions -- one entry per
   '[[profiles::exempt(profile, angle_header: "NAME")]]'/
   quote_header:.  A plain vec, not GTY-marked: this bookkeeping is
   pure front-end, compile-time-only state, exactly like profiles_
   enforced_mask above -- never touched by the GC or persisted
   anywhere.  */

struct profiles_exemption
{
  unsigned profile_bit;
  bool angle;
  const char *header_name;
};

static vec<profiles_exemption> profiles_exemptions;

/* ATTR is a profiles::exempt attribute (TREE_VALUE (ATTR) is the
   nested TREE_LIST cp_parser_profiles_exempt_args built -- see that
   function's own comment in parser.cc for the exact shape).
   Validates placement (the same "before any declaration" restriction
   profiles_handle_enforce_attribute has, and for the same reason: an
   exemption must be visible before anything -- including the
   exempted header's own contents, wherever it's #included -- gets
   checked against it) and registers the exemption for the rest of
   the translation unit.  */

static void
profiles_handle_exempt_attribute (tree attr, location_t loc)
{
  tree arg_list = TREE_VALUE (attr);
  if (arg_list == NULL_TREE || arg_list == error_mark_node)
    /* Parse error already diagnosed by cp_parser_profiles_exempt_args.  */
    return;

  tree profile_name_id = TREE_PURPOSE (arg_list);
  tree rest = TREE_VALUE (arg_list);
  tree angle_cst = TREE_PURPOSE (rest);
  tree header_str = TREE_VALUE (rest);

  if (current_namespace != global_namespace)
    {
      error_at (loc, "%<profiles::exempt%> only allowed at global scope");
      return;
    }
  if (profiles_seen_nonempty_declaration_p)
    {
      error_at (loc, "%<profiles::exempt%> must appear before any "
		"declaration in the translation unit");
      return;
    }

  const char *profile_name = IDENTIFIER_POINTER (profile_name_id);
  unsigned bit = profiles_lookup (profile_name);
  if (!bit)
    {
      error_at (loc, "unknown profile %qs", profile_name);
      return;
    }

  profiles_exemption exemption;
  exemption.profile_bit = bit;
  exemption.angle = !integer_zerop (angle_cst);
  exemption.header_name = xstrdup (TREE_STRING_POINTER (header_str));
  profiles_exemptions.safe_push (exemption);
}

/* Give STD_ATTRS -- the attribute-specifier-seq of an empty-declaration
   at location ATTRS_LOC -- real semantic meaning, matching what the
   standard actually says ("the attribute-specifier-seq appertains to
   the empty-declaration") instead of the unconditional "attribute
   ignored" warning cp_parser_declaration used to give it regardless of
   what the attribute was.

   profiles::enforce and profiles::exempt (Phase 5) are recognized so
   far. This deliberately does not route through decl_attributes
   (attribs.cc): that function requires a real decl/type as its own
   first argument and is used throughout the compiler on that
   assumption, so making arbitrary attribute-table entries (including
   plugin-registered ones) usable on an empty-declaration -- which has
   no decl to attach to at all -- is a separate, materially larger
   undertaking than this one attribute namespace needs, not something
   to fold in here.  Anything this function doesn't recognize keeps
   exactly the same generic warning empty-declarations have always
   gotten.  */

void
cp_finish_empty_declaration (location_t attrs_loc, tree std_attrs)
{
  bool recognized_any = false;
  for (tree a = std_attrs; a; a = TREE_CHAIN (a))
    {
      tree name = get_attribute_name (a);
      tree ns = get_attribute_namespace (a);
      if (ns == profiles_identifier && is_attribute_p ("enforce", name))
	{
	  profiles_handle_enforce_attribute (a, attrs_loc);
	  recognized_any = true;
	}
      else if (ns == profiles_identifier && is_attribute_p ("exempt", name))
	{
	  profiles_handle_exempt_attribute (a, attrs_loc);
	  recognized_any = true;
	}
      else if (ns == profiles_identifier && is_attribute_p ("require", name))
	{
	  error_at (attrs_loc, "%<profiles::require%> may only appear on a "
		    "module import declaration");
	  recognized_any = true;
	}
    }

  if (!recognized_any
      && std_attrs != NULL_TREE
      && any_nonignored_attribute_p (std_attrs))
    warning_at (attrs_loc, OPT_Wattributes, "attribute ignored");
}

/* Scan ATTRS (an ordinary attribute-specifier-seq's TREE_LIST chain)
   for a profiles::enforce or profiles::exempt entry; if found, emit
   the same "only appertains to its own, standalone declaration" error
   handle_profiles_declaration_only_attribute (tree.cc) gives when
   decl_attributes reaches one of these two names the ordinary way,
   and return true.

   Needed because a declaration that instead defines/redeclares a
   class/union/enum type with no separate object being declared (a
   bare 'struct Foo {};', the shape check_tag_decl, decl.cc,
   processes) never calls decl_attributes for its own leading
   attributes at all -- check_tag_decl and the "attribute following a
   class-specifier" case (cp_parser_decl_specifier_seq, parser.cc)
   both instead call warn_misplaced_attr_for_class_type directly,
   which used to give only the same generic "attribute ignored"
   warning no matter which attribute was actually misplaced.  Both of
   those callers already have their own misplaced attribute list and
   a real location on hand, so this takes both explicitly rather than
   relying on input_location.  */

bool
profiles_diagnose_misplaced_enforce_or_exempt (location_t loc, tree attrs)
{
  for (tree a = attrs; a; a = TREE_CHAIN (a))
    {
      tree name = get_attribute_name (a);
      tree ns = get_attribute_namespace (a);
      if (ns == profiles_identifier
	  && (is_attribute_p ("enforce", name)
	      || is_attribute_p ("exempt", name)
	      || is_attribute_p ("require", name)))
	{
	  profiles_error_declaration_only_attribute (loc, name);
	  return true;
	}
    }
  return false;
}

/* Shared by the scan above and handle_profiles_declaration_only_
   attribute (tree.cc, the decl_attributes-table handler for these
   same two names): the one place the actual "you used profiles::
   enforce/exempt wrong" message text lives, so the two call sites
   can never drift apart from each other.  */

void
profiles_error_declaration_only_attribute (location_t loc, tree name)
{
  if (is_attribute_p ("require", name))
    {
      error_at (loc, "%<profiles::require%> may only appear on a module "
		"import declaration");
      return;
    }
  error_at (loc,
	    "%<profiles::%E%> only appertains to its own, standalone "
	    "declaration terminated by %<;%> (e.g. "
	    "%<[[profiles::%E(std::init)]];%>); it cannot attach to a "
	    "following declaration, did you forget a semicolon?",
	    name, name);
}

void
init_profiles (void)
{
  /* Deliberately empty: both profile-checking passes are no longer
     spliced into the normal whole-program "ssa"-relative pipeline
     (that ran them only once the WHOLE translation unit had reached
     end-of-compilation with zero errors anywhere in it -- see
     profiles_eager_check_function's own comment for why).  The pass
     *objects* (make_pass_init_profile_gimple, make_pass_
     invalidation_profile_gimple) are still what actually get run --
     just directly, per function, from profiles_eager_check_function,
     never through register_pass/the pass manager's own pipeline.

     Registering them the old way would not just double-report: the
     whole-program driver that normally runs anything spliced in next
     to "ssa" (pass_build_ssa_passes, a SIMPLE_IPA_PASS in passes.cc)
     has its own "bool gate () { return !seen_error () && !in_lto_p; }"
     -- the exact same whole-TU error gate this eager mechanism exists
     to route around -- so leaving the old registration in place would
     silently reintroduce the very bug being fixed for every function
     this eager hook did NOT already reach first.  */
}

/* Lazily-constructed, process-lifetime pass objects, run directly (via
   execute_pass_list) from profiles_eager_check_function below rather
   than through the pass manager's own registered pipeline -- see
   init_profiles's comment for why they are no longer registered.  */

static gimple_opt_pass *profiles_init_pass;
static gimple_opt_pass *profiles_invalidation_pass;
static gimple_opt_pass *profiles_concurrency_pass;
static gimple_opt_pass *profiles_build_ssa_pass;

/* Run both profile-checking GIMPLE passes on FNDECL's own body right
   now, eagerly, rather than waiting for the normal end-of-compilation
   pipeline -- called from expand_or_defer_fn (semantics.cc) once
   FNDECL's body is complete, the same choke point every kind of
   function (ordinary, implicit special member, lambda, coroutine,
   template instantiation, synthesized global initializer) already
   funnels through.

   Why: symbol_table::compile (cgraphunit.cc) gates SSA construction
   and every GIMPLE pass -- including these two -- on the WHOLE
   translation unit being free of front-end errors (a language-
   agnostic, deliberately-conservative gate: once anything has gone
   wrong anywhere, further GIMPLE-level work on unrelated functions is
   normally not worth doing). That silently suppressed both profile
   checkers' own diagnostics for every function in a TU that had even
   one, unrelated, front-end error anywhere else in it. Running here
   instead -- inside the C++ front end itself, per function, the
   moment each function's own body is otherwise complete -- makes our
   diagnostics depend only on that one function's own body, matching
   how every other front-end error is already reported (the front end
   keeps going after an error, function by function).  Deliberately
   does not touch symbol_table::compile's own gate: that stays exactly
   as conservative as before, for every other GIMPLE pass, in every
   other language.  */

/* profiles_eager_check_function itself (below) must never call
   cgraph_node::analyze/execute_pass_list while ANOTHER call to it is
   already on the C++ call stack: analyzing/gimplifying one function
   can itself trigger implicit instantiation and finalization of
   OTHER functions as a side effect (confirmed empirically -- a
   single ordinary call to std::construct_at inside main(), under
   -std=c++20, transitively finalizes enough of the standard library
   that this happened many levels deep), each of which calls
   expand_or_defer_fn, hence this function, again, *before* the outer
   call has returned.  The normal (deferred-to-end-of-TU) pipeline
   never has this problem: it processes functions off a flat
   worklist, never recursively.  Doing the real work synchronously
   and recursively here blew the compiler's own C++ stack (a genuine
   stack overflow, reproduced directly: forcibly gimplifying enough
   of <memory>'s implicitly-instantiated helpers this way, each
   nested inside the last one's own gimplification, crashed with a
   deeply repeating gimplify_stmt/gimplify_expr recursion in the
   backtrace).  Fixed the same way the deferred pipeline avoids it:
   a re-entrant call is queued instead of recursed into, and only the
   OUTERMOST call drains the queue, iteratively.

   Every function is queued, never checked where it is finished:
   analyzing runs passes, which end in ggc_collect, and the parser up
   the stack may hold trees in locals that are not GC roots (a call's
   argument vector around a lambda, a class still being defined, the
   static-initializer list c_parse_final_cleanups builds with GC
   disabled).  Collecting there freed them.  The queue is drained by
   profiles_eager_check_drain only where the front end itself lets the
   collector run: expand_or_defer_fn at function_depth 0 (where
   cgraph_node::finalize_function collects) and the end of
   c_parse_final_cleanups.  A GC root, since collections run while
   functions wait in it.  */
static bool profiles_eager_check_active;
static GTY(()) vec<tree, va_gc> *profiles_eager_check_pending;

/* A distinct hazard from the re-entrancy one just above: a lambda's own
   call operator reaches expand_or_defer_fn (via finish_lambda_function,
   lambda.cc) the moment its body finishes parsing -- BEFORE the
   enclosing cp_parser_lambda_expression (parser.cc) calls finish_struct
   on the closure type itself, which is what actually adds the by-
   reference/by-value CAPTURE fields and (via fixup_type_variants,
   class.cc) propagates them to every qualified variant already built,
   including the const-qualified one operator() const's own 'this'
   parameter points to. Under the normal, deferred pipeline this
   ordering is harmless (real gimplification never happens until end of
   TU, long after finish_struct has run); calling cgraph_node::analyze
   synchronously here can catch the closure type in this genuinely
   incomplete, pre-finish_struct state instead -- confirmed directly via
   gdb: the const-qualified variant's own TYPE_FIELDS still lacked the
   capture field fixup_type_variants was about to add, so gimplifying a
   COMPONENT_REF onto it (component_ref_field_offset, gimplify.cc)
   returned NULL, crashing is_gimple_min_invariant. Any FUNCTION_DECL
   whose own DECL_CONTEXT is still an incomplete class/union -- not
   lambda-specific, though a lambda's call operator is the one case this
   is actually reachable for, since an ordinary member function's class
   is already complete by normal C++ deferred-body-parsing rules -- is
   deferred here and retried by profiles_eager_check_type_complete once
   finish_struct (class.cc) actually finishes that type.  */
static GTY(()) vec<tree, va_gc> *profiles_eager_check_deferred_until_complete;

/* D4324/P2680: mirrors contracts_gimple_eager_check_function's own
   identical, later-found hazard (contracts-gimple.cc) exactly --
   confirmed directly, via a dedicated dg-do run regression test this
   project's own profiles suite had never had before (every other test
   here is dg-do compile only, so this exact bug was invisible to the
   whole rest of this directory): gimplify_function_tree (called from
   node->analyze () in profiles_eager_check_function_1 below)
   unconditionally clears DECL_SAVED_TREE, which c_parse_final_
   cleanups's own deferred_fns vague-linkage resolution sweep (decl2.cc,
   "we lie to the back end, pretending that some functions are not
   defined when they really are... but we must stop lying when the
   functions are referenced") depends on still being intact outside of
   genuine end-of-TU -- its own "if (!DECL_SAVED_TREE (decl)) continue;"
   silently skips any entry whose DECL_SAVED_TREE is already gone,
   leaving a vague-linkage (comdat/inline) function's own tentative
   "assume DECL_EXTERNAL" linkage decision (tentative_decl_linkage,
   decl2.cc) stuck forever -- its body silently never emitted, despite
   a completely ordinary, genuinely-called definition. Unlike the
   constexpr case just above (unconditionally skipped, never deferred:
   profiles never needs a constexpr function's own body checked, so
   there is no reason to risk this at all for it), an ordinary vague-
   linkage function DOES need checking, so it is deferred instead, to
   the one point already known to be safe: genuine end-of-TU, right
   after c_parse_final_cleanups sets at_eof to 3 (mirroring exactly
   where contracts_gimple_eager_check_drain_at_eof's own identical
   queue is drained).  */
static GTY(()) vec<tree, va_gc> *profiles_eager_check_deferred_until_eof;

/* Members a constructor leaves neither in its mem-initializer list nor
   with a default member initializer (an NSDMI), recorded by emit_mem_
   initializers (init.cc) instead of being diagnosed there: the front end
   emits the mem-initializers BEFORE it parses the body, so it cannot
   tell whether the body assigns the member.  The question is answered
   where the body is visible, by the same "definitely assigned before any
   read, on every path to an exit" analysis the [[uninit]] member check
   already uses (ip_check_deferred_member_initialization, init-profile-
   gimple.cc).  Each entry is a TREE_LIST: TREE_PURPOSE is the
   constructor, TREE_VALUE the member.  A GC root, since a collection may
   happen while an entry waits for its constructor to be gimplified.  */
static GTY(()) vec<tree, va_gc> *profiles_deferred_member_inits;

static void profiles_eager_check_function_1 (tree fndecl,
					      bool is_eof_drain = false);

/* Called from finish_struct (class.cc) the moment TYPE is fully
   complete -- retries any FUNCTION_DECL whose own eager check was
   deferred above because its DECL_CONTEXT (this same TYPE, or perhaps
   some other type that also happened to complete first) wasn't ready
   yet. Routes back through the public profiles_eager_check_function
   entry point, not _1 directly, so the existing re-entrancy guard above
   still applies for free if finish_struct itself happens to run while
   another eager check is already active; a retried fndecl whose type
   is STILL incomplete (a different, still-open type) simply gets
   re-deferred by the same check that pushed it here, to be retried
   again at the next finish_struct completion -- safe, no infinite loop.
   The is_empty () fast path keeps this a no-op for the overwhelming
   majority of class completions, which never touch this list at all.  */

void
profiles_eager_check_type_complete (tree)
{
  if (vec_safe_is_empty (profiles_eager_check_deferred_until_complete))
    return;
  for (tree fndecl : *profiles_eager_check_deferred_until_complete)
    vec_safe_push (profiles_eager_check_pending, fndecl);
  vec_safe_truncate (profiles_eager_check_deferred_until_complete, 0);
}

void
profiles_eager_check_function (tree fndecl)
{
  /* Cheap, unconditional no-op for the overwhelmingly common case: no
     profile active (enforced OR merely warned) anywhere in this
     translation unit at all.  Must come before anything else below --
     no cgraph/GIMPLE work of any kind happens when neither profile is
     active.  */
  if (!profiles_active_p ("std::init")
      && !profiles_active_p ("std::invalidation")
      && !profiles_active_p ("std::concurrency")
      && !profiles_active_p ("std::sequential"))
    return;

  vec_safe_push (profiles_eager_check_pending, fndecl);
}

/* Check the queued functions, in the order they were finished (a
   lambda before its enclosing function), if the collector may run
   here: see profiles_eager_check_pending.  Checking one may queue
   more (instantiation); they are checked in the same drain.  */

void
profiles_eager_check_drain (void)
{
  if (profiles_eager_check_active || function_depth > 0
      || vec_safe_is_empty (profiles_eager_check_pending))
    return;

  profiles_eager_check_active = true;
  for (unsigned i = 0; i < profiles_eager_check_pending->length (); ++i)
    profiles_eager_check_function_1 ((*profiles_eager_check_pending)[i]);
  profiles_eager_check_pending->truncate (0);
  profiles_eager_check_active = false;
}

static void
profiles_eager_check_function_1 (tree fndecl, bool is_eof_drain)
{

  /* A body deserialized from an imported module's BMI never went
     through this translation unit's own finish_function/expand_or_
     defer_fn the first time around -- it was already (or will be)
     checked while compiling the module it's defined in.  Re-checking
     it here, in every importer, would be a real, additional scope
     (C++20 modules support), not something P3446R0/P4222 profile
     enforcement asks for -- skip it.  */
  if (DECL_LANG_SPECIFIC (fndecl) && DECL_MODULE_IMPORT_P (fndecl))
    return;

  /* Skip consteval functions: they never execute at runtime and
     expand_or_defer_fn discards their bodies immediately.  */
  if (DECL_IMMEDIATE_FUNCTION_P (fndecl))
    return;

  /* Nothing on this function's own body could ever be diagnosed
     anyway, for any profile actually enforced, if its own location is
     exempt from every one of them -- so there is no reason to risk
     eagerly gimplifying it at all.  Deliberately reuses profiles_
     header_exempt_p itself (the exact predicate every real diagnostic
     site is already gated on) rather than a bare in_system_header_at
     check: this project's own in-tree DejaGnu harness compiles
     against libstdc++ with plain -I, not -isystem, specifically so
     library-header warnings stay visible during testing -- meaning
     none of its headers are actually marked as system headers at
     all, and this eager mechanism needs the exact same "exempt in
     practice" notion profiles_header_exempt_p already computes
     (system header OR an explicit [[profiles::exempt]]), not the
     narrower, purely-lexical one.  Confirmed empirically: a bare
     in_system_header_at guard let a lambda deep inside <bits/basic_
     string.h> (reached, transitively, from a construct_at test that
     only exempts "memory" -- covering basic_string.h too, since it is
     on <memory>'s own #include chain) through to eager gimplification
     under the real harness, where it segfaulted; it was never
     reached at all in isolated manual testing, which used -isystem
     and so made in_system_header_at itself enough to hide the gap.  */
  bool exempt_from_every_active_profile = true;
  if (profiles_active_p ("std::init")
      && !profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
				     "std::init"))
    exempt_from_every_active_profile = false;
  if (profiles_active_p ("std::invalidation")
      && !profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
				     "std::invalidation"))
    exempt_from_every_active_profile = false;
  if (profiles_active_p ("std::concurrency")
      && !profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
				     "std::concurrency"))
    exempt_from_every_active_profile = false;
  if (profiles_active_p ("std::sequential")
      && !profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
				     "std::sequential"))
    exempt_from_every_active_profile = false;
  if (exempt_from_every_active_profile)
    return;

  if (!DECL_STRUCT_FUNCTION (fndecl))
    return;

  /* See profiles_eager_check_deferred_until_complete's own comment: a
     lambda's call operator can reach here before its closure type's own
     finish_struct has run.  */
  tree ctx = DECL_CONTEXT (fndecl);
  if (ctx && RECORD_OR_UNION_TYPE_P (ctx) && !COMPLETE_TYPE_P (ctx))
    {
      vec_safe_push (profiles_eager_check_deferred_until_complete, fndecl);
      return;
    }

  cgraph_node *node = cgraph_node::get_create (fndecl);
  if (node->analyzed)
    /* Already processed (e.g. reached a second time through a clone,
       or a path that calls expand_or_defer_fn more than once for the
       same decl).  */
    return;

  /* Defer constexpr and vague-linkage functions until at_eof == 3 so
     gimplification does not clobber DECL_SAVED_TREE while constant
     evaluation or deferred_fns linkage resolution still needs it.  */
  if ((DECL_DECLARED_CONSTEXPR_P (fndecl) || vague_linkage_p (fndecl))
      && !is_eof_drain)
    {
      vec_safe_push (profiles_eager_check_deferred_until_eof, fndecl);
      return;
    }

  /* Mirrors cgraph_node::add_new_function's own FINISHED-state
     handling (cgraphunit.cc) -- deliberately not calling that
     function directly, which gcc_unreachable()s on any symtab->state
     other than the handful it knows about, and the state for the
     entire duration of front-end parsing (PARSING) isn't one of
     them.  */
  node->definition = true;
  node->analyze ();
  push_cfun (DECL_STRUCT_FUNCTION (fndecl));
  gimple_register_cfg_hooks ();
  bitmap_obstack_initialize (NULL);

  /* Build SSA directly -- via pass_build_ssa itself (its own pass_data
     is literally named "ssa", the exact pass name both checkers used
     to be registered relative to) -- rather than through pass_
     manager::execute_early_local_passes (which also runs pass_early_
     inline and the whole early-optimization suite right after it,
     PUSH_INSERT_PASSES_WITHIN (pass_local_optimization_passes) in
     passes.def).  That matters here specifically: early inlining
     requires an always_inline callee's body to already be gimplified
     and ready, a guarantee that only holds once the WHOLE translation
     unit has been through cgraph_node::analyze at least once (which
     the normal, flat, end-of-TU worklist provides but this per-
     function, mid-parse hook does not -- confirmed empirically,
     "inlining failed in call to 'always_inline' ... function body
     not available" followed by a genuine segfault, gimplifying a
     libstdc++-internal always_inline helper (__gthread_active_p)
     whose caller happened to be reached, eagerly, before it was).
     Neither profile-checking pass needs anything beyond PROP_ssa
     (see their own pass_data), so building SSA alone is sufficient
     and sidesteps the whole hazard.  */
  if (!gimple_in_ssa_p (DECL_STRUCT_FUNCTION (fndecl)))
    {
      if (!profiles_build_ssa_pass)
	profiles_build_ssa_pass = make_pass_build_ssa (g);
      execute_pass_list (cfun, profiles_build_ssa_pass);
    }

  /* Run our two checkers directly on this one function, right now --
     not by relying on being spliced into any pass list (they no
     longer are, see init_profiles) but by invoking the pass objects
     themselves.  Each pass's own gate () already checks
     profiles_active_p for its own profile name, so calling both
     unconditionally here is safe and cheap even when only one of the
     two profiles is actually active (enforced or merely warned).  */
  if (!profiles_init_pass)
    profiles_init_pass = make_pass_init_profile_gimple (g);
  if (!profiles_invalidation_pass)
    profiles_invalidation_pass = make_pass_invalidation_profile_gimple (g);
  if (!profiles_concurrency_pass)
    profiles_concurrency_pass = make_pass_concurrency_profile_gimple (g);
  execute_pass_list (cfun, profiles_init_pass);
  execute_pass_list (cfun, profiles_invalidation_pass);
  execute_pass_list (cfun, profiles_concurrency_pass);

  bitmap_obstack_release (NULL);
  pop_cfun ();
}

/* Called from c_parse_final_cleanups (decl2.cc) right after at_eof is
   set to 3 -- the one point already known to be safe (see profiles_
   eager_check_deferred_until_eof's own comment above) for analyzing
   every vague-linkage function deferred above.  Loops over both queues
   until both are empty, not just profiles_eager_check_deferred_until_
   eof alone: processing one deferred function can itself reach
   expand_or_defer_fn for another (ordinary re-entrancy, same as the
   normal eager path), which routes back through the public entry point
   and so may push onto EITHER queue while this is draining.  Mirrors
   contracts_gimple_eager_check_drain_at_eof (contracts-gimple.cc)
   exactly.  */

void
profiles_eager_check_drain_at_eof (void)
{
  /* Whatever is still queued (its function was finished where the
     collector could not run, and nothing at function_depth 0 came
     after), then whatever was deferred to here.  */
  profiles_eager_check_drain ();
  if (!vec_safe_is_empty (profiles_eager_check_deferred_until_eof))
    {
      profiles_eager_check_active = true;
      while (!vec_safe_is_empty (profiles_eager_check_deferred_until_eof)
	     || !vec_safe_is_empty (profiles_eager_check_pending))
	{
	  if (!vec_safe_is_empty (profiles_eager_check_deferred_until_eof))
	    profiles_eager_check_function_1
	      (profiles_eager_check_deferred_until_eof->pop (),
	       /*is_eof_drain=*/true);
	  else
	    profiles_eager_check_function_1
	      (profiles_eager_check_pending->pop ());
	}
      profiles_eager_check_active = false;
    }
  /* Anything still deferred here belongs to a constructor that was never
     gimplified in this TU; its body is gone, so its check can no longer
     be answered.  */
  vec_safe_truncate (profiles_deferred_member_inits, 0);
}

bool
profiles_uninit_p (tree decl)
{
  if (!decl || !DECL_P (decl))
    return false;
  return lookup_attribute ("uninit", DECL_ATTRIBUTES (decl)) != NULL_TREE
	 || lookup_attribute ("uninitialized", DECL_ATTRIBUTES (decl)) != NULL_TREE;
}

tree
profiles_strip_uninit_attributes (tree decl)
{
  if (!decl || !DECL_P (decl))
    return NULL_TREE;
  tree attrs = remove_attribute ("uninit", DECL_ATTRIBUTES (decl));
  attrs = remove_attribute ("uninitialized", attrs);
  DECL_ATTRIBUTES (decl) = attrs;
  return attrs;
}

/* Record that CTOR leaves FIELD neither in its mem-initializer list nor
   with an NSDMI, so the initialization check for FIELD is made where
   CTOR's body is visible rather than here.  See profiles_deferred_
   member_inits' own comment.  */

void
profiles_defer_member_init_check (tree ctor, tree field)
{
  gcc_assert (ctor && DECL_P (ctor) && field && DECL_P (field));
  vec_safe_push (profiles_deferred_member_inits,
		 build_tree_list (ctor, field));
}

/* Moves the members whose check was deferred for CTOR into OUT, removing
   them from the pending list.  True if there were any.  */

bool
profiles_take_deferred_member_init_checks (tree ctor, vec<tree> *out)
{
  if (vec_safe_is_empty (profiles_deferred_member_inits))
    return false;
  bool any = false;
  unsigned int n = profiles_deferred_member_inits->length ();
  for (unsigned int i = 0; i < n; )
    {
      tree entry = (*profiles_deferred_member_inits)[i];
      if (TREE_PURPOSE (entry) == ctor)
	{
	  out->safe_push (TREE_VALUE (entry));
	  (*profiles_deferred_member_inits)[i]
	    = (*profiles_deferred_member_inits)[--n];
	  any = true;
	  continue;
	}
      ++i;
    }
  vec_safe_truncate (profiles_deferred_member_inits, n);
  return any;
}

bool
profiles_uninit_pointee_p (tree decl)
{
  return lookup_attribute ("ref_to_uninit", DECL_ATTRIBUTES (decl)) != NULL_TREE
	 || lookup_attribute ("must_init", DECL_ATTRIBUTES (decl)) != NULL_TREE;
}

/* True if FNDECL (a non-static member function) carries
   [[not_invalidating]] directly on itself (as opposed to on one of its
   own parameters -- see profiles_not_invalidating_at_position_p just
   below for that case).  */

bool
profiles_not_invalidating_p (tree fndecl)
{
  return lookup_attribute ("not_invalidating", DECL_ATTRIBUTES (fndecl))
	 != NULL_TREE;
}

/* True if FNDECL's parameter at 1-based POSITION carries
   [[not_invalidating]] -- consults the synthesized function-level
   "profiles_not_invalidating_flavor" marker (grokfndecl, decl.cc)
   rather than the PARM_DECL directly, for the same "still correct for
   a declared-but-undefined callee" reason profiles_uninit_flavor_at_
   position_p does.  */

bool
profiles_not_invalidating_at_position_p (tree fndecl, unsigned position)
{
  tree marker = lookup_attribute ("profiles_not_invalidating_flavor",
				   DECL_ATTRIBUTES (fndecl));
  if (!marker)
    return false;
  for (tree e = TREE_VALUE (marker); e; e = TREE_CHAIN (e))
    if (TREE_INT_CST_LOW (TREE_PURPOSE (e)) == position)
      return true;
  return false;
}

/* True if EXP -- the operand of a delete-expression, after ordinary
   expression semantics have run but before delete_sanity's own
   pointer-conversion (decl2.cc) -- is a reference to a declaration
   carrying [[owning_ptr]]/[[owner]].  P4296R0's Negative Baseline
   (S7.2, [ub:expr.delete.mismatch]) requires this of every deleted
   pointer; anything this can't trace back to a single, directly-named
   declaration (an arbitrary expression, a temporary, a call result)
   is conservatively treated as NOT owning -- "erring on the safe
   side", the same stance the paper itself takes throughout S7.2.

   Also used directly on a bare FUNCTION_DECL to answer "is this
   function's own return value owner-flavored" -- a FUNCTION_DECL
   argument is already DECL_P and isn't a location wrapper, CONVERT_
   EXPR_P, NON_LVALUE_EXPR, or COMPONENT_REF, so it sails through the
   stripping/unwrapping steps below unchanged and falls straight into
   the same DECL_ATTRIBUTES lookup -- no separate predicate needed,
   the same way profiles_uninit_pointee_p is reused as-is for
   [[ref_to_uninit]]'s own return-flavor case.  */

bool
profiles_owning_ptr_p (tree exp)
{
  STRIP_ANY_LOCATION_WRAPPER (exp);
  while (CONVERT_EXPR_P (exp) || TREE_CODE (exp) == NON_LVALUE_EXPR)
    {
      exp = TREE_OPERAND (exp, 0);
      STRIP_ANY_LOCATION_WRAPPER (exp);
    }
  if (TREE_CODE (exp) == COMPONENT_REF)
    exp = TREE_OPERAND (exp, 1);
  if (!DECL_P (exp))
    return false;
  if (TREE_CODE (exp) == FUNCTION_DECL)
    {
      if (TREE_CODE (TREE_TYPE (TREE_TYPE (exp))) != POINTER_TYPE)
	return false;
    }
  else if (TREE_CODE (TREE_TYPE (exp)) != POINTER_TYPE)
    return false;
  return lookup_attribute ("owning_ptr", DECL_ATTRIBUTES (exp)) != NULL_TREE
	 || lookup_attribute ("owner", DECL_ATTRIBUTES (exp)) != NULL_TREE;
}

/* True if EXP -- after stripping the same location-wrapper/conversion
   layers profiles_owning_ptr_p itself strips above -- is a call to
   std::as_owner.  Unlike profiles_owning_ptr_p, this never needs to
   reach a COMPONENT_REF/DECL_P: a call is recognized directly via its
   own callee, the same cp_get_callee_fndecl_nofold + decl_in_std_
   namespace_p pattern already used elsewhere in the front end for
   AST-level std-call recognition (e.g. init.cc's own allocator-
   argument scan).  See profiles.h's own comment for the full
   rationale and the GIMPLE-level analogue this must stay paired
   with.  */

bool
profiles_as_owner_call_p (tree exp)
{
  STRIP_ANY_LOCATION_WRAPPER (exp);
  while (CONVERT_EXPR_P (exp) || TREE_CODE (exp) == NON_LVALUE_EXPR)
    {
      exp = TREE_OPERAND (exp, 0);
      STRIP_ANY_LOCATION_WRAPPER (exp);
    }
  tree fn = cp_get_callee_fndecl_nofold (exp);
  if (!fn || !decl_in_std_namespace_p (fn))
    return false;
  tree id = DECL_NAME (fn);
  return id && id_equal (id, "as_owner");
}

/* True if FNDECL's parameter at 1-based POSITION carries
   [[owning_ptr]]/[[owner]] -- consults the synthesized function-level
   "profiles_owning_flavor" marker (grokfndecl, decl.cc), the same
   "still correct for a declared-but-undefined callee" reason
   profiles_uninit_flavor_at_position_p/profiles_not_invalidating_at_
   position_p both already rely on.  Used by the owner-consumption
   checker (invalidation-profile-gimple.cc) to recognize "this call
   argument is passed to an owner-accepting sink parameter" as a
   consuming event.  */

bool
profiles_owning_ptr_at_position_p (tree fndecl, unsigned position)
{
  tree marker = lookup_attribute ("profiles_owning_flavor",
				   DECL_ATTRIBUTES (fndecl));
  if (!marker)
    return false;
  for (tree e = TREE_VALUE (marker); e; e = TREE_CHAIN (e))
    if (TREE_INT_CST_LOW (TREE_PURPOSE (e)) == position)
      {
	unsigned idx = 1;
	for (tree a = TYPE_ARG_TYPES (TREE_TYPE (fndecl)); a;
	     a = TREE_CHAIN (a), ++idx)
	  if (idx == position)
	    return TREE_CODE (TREE_VALUE (a)) == POINTER_TYPE;
	return true;
      }
  return false;
}

static vec<location_t> explicit_dtor_locs;

void
profiles_record_explicit_dtor_loc (location_t loc)
{
  if (loc == UNKNOWN_LOCATION)
    return;
  explicit_dtor_locs.safe_push (loc);
}

bool
profiles_explicit_dtor_loc_p (location_t loc)
{
  if (loc == UNKNOWN_LOCATION || explicit_dtor_locs.is_empty ())
    return false;
  const char *f = LOCATION_FILE (loc);
  int line = LOCATION_LINE (loc);
  if (!f)
    return false;
  for (unsigned i = 0; i < explicit_dtor_locs.length (); ++i)
    {
      location_t rec = explicit_dtor_locs[i];
      const char *rf = LOCATION_FILE (rec);
      if (rf && LOCATION_LINE (rec) == line && strcmp (f, rf) == 0)
	return true;
    }
  return false;
}

bool
profiles_uninit_flavor_at_position_p (tree fndecl, unsigned position,
				      bool must_init_only)
{
  tree marker = lookup_attribute ("profiles_uninit_flavor",
				  DECL_ATTRIBUTES (fndecl));
  if (!marker)
    return false;
  for (tree e = TREE_VALUE (marker); e; e = TREE_CHAIN (e))
    if (TREE_INT_CST_LOW (TREE_PURPOSE (e)) == position)
      return !must_init_only || TREE_INT_CST_LOW (TREE_VALUE (e)) != 0;
  return false;
}

/* True if RESOLVED_PATH's own #include spelling (as it was itself
   named by whatever file #included it) matches a registered
   exemption for BIT.  A single, non-transitive check of one file --
   profiles_header_exempt_p below is what walks the whole chain.  */

static bool
profiles_spelling_exempt_p (unsigned bit, const char *resolved_path)
{
  const char *spelled_name;
  bool angle;
  if (!cpp_get_include_spelling (parse_in, resolved_path, &spelled_name,
				 &angle))
    return false;

  for (unsigned i = 0; i < profiles_exemptions.length (); ++i)
    {
      const profiles_exemption &e = profiles_exemptions[i];
      if (e.profile_bit == bit && e.angle == angle
	  && strcmp (e.header_name, spelled_name) == 0)
	return true;
    }
  return false;
}

/* P3589: registered profiles::suppress ranges -- one entry per
   '[[profiles::suppress(profile)]]' attached to an ordinary
   declaration, registered by profiles_register_suppression once
   cp_finish_decl (decl.cc) knows the declaration's own full source
   extent (unlike profiles::enforce/exempt, this attribute survives
   parsing onto the DECL's own DECL_ATTRIBUTES -- see tree.cc's own
   handle_profiles_suppress_attribute). A plain vec, not GTY-marked,
   for the same reason profiles_exemptions above isn't.  */

struct profiles_suppression
{
  unsigned profile_bit;
  location_t start;
  location_t end;
  /* True for a function-level suppression still being parsed (opened
     by profiles_open_function_suppressions at the start of the
     function's own body, before its END is knowable) -- see that
     function's own comment.  END is meaningless while this is true;
     profiles_suppressed_at_p treats an open range as unbounded from
     START onward instead of consulting it.  Always false for a
     suppression registered the ordinary way (profiles_register_
     suppression), whose START and END are both already known.  */
  bool open;
};

static vec<profiles_suppression> profiles_suppressions;

/* One vec of profiles_suppressions indices per currently-being-parsed
   function body, pushed by profiles_open_function_suppressions and
   popped by profiles_close_function_suppressions -- a plain stack
   because bodies nest (a lambda's own operator() is itself a
   function whose body is parsed while its enclosing function's own
   body is still open).  */

static vec<vec<unsigned>> profiles_open_suppression_frames;

/* True if RULE_NAME names a sub-rule the profile identified by BIT
   actually recognizes for individual suppression via suppress's
   'rule: "..."' argument.  Neither std::init nor std::invalidation
   register any sub-rules right now, so this unconditionally returns
   false today -- it exists as the one place a future profile with
   real sub-rules would list them, so a 'rule:' argument has somewhere
   real to be checked against instead of being accepted uncritically
   (or, before this, crashing further down the pipeline).  */

static bool
profiles_valid_subrule_p (unsigned bit ATTRIBUTE_UNUSED,
			  const char *rule_name ATTRIBUTE_UNUSED)
{
  return false;
}

void
profiles_register_suppression (const char *profile_name,
			       const char *rule_name,
			       location_t start, location_t end)
{
  unsigned bit = profiles_lookup (profile_name);
  if (!bit)
    {
      error_at (start, "unknown profile %qs", profile_name);
      return;
    }

  if (rule_name && !profiles_valid_subrule_p (bit, rule_name))
    {
      error_at (start, "profile %qs has no sub-rule %qs to suppress",
		profile_name, rule_name);
      return;
    }

  profiles_suppression s;
  s.profile_bit = bit;
  s.start = start;
  s.end = end;
  s.open = false;
  profiles_suppressions.safe_push (s);
}

/* P3589: a function-DEFINITION's own '[[profiles::suppress(profile)]]'
   is registered here, at the very start of its body (called from
   start_preparsed_function, decl.cc) rather than at the end
   (finish_function, where profiles_close_function_suppressions below
   does the corresponding close) the way every other suppress
   attachment point (a declaration or statement, both fully parsed --
   and so fully bounded -- before cp_finish_decl/cp_parser_statement
   ever registers them) can afford to. A local variable declared
   without an initializer is diagnosed immediately, in cp_finish_decl,
   while the enclosing function's own body is still being parsed --
   long before finish_function's own end-of-body hook would otherwise
   register the suppression range covering it. Registering (uncertain,
   open-ended) ranges here instead, and only pinning down their real
   END once finish_function knows it, is what actually lets a
   function-level suppress cover such a diagnostic; unlike
   profiles_process_suppress_attributes, this also VALIDATES (unknown
   profile / unrecognized sub-rule) at exactly the same point it always
   has (DECL_SOURCE_LOCATION (fndecl), matching every other suppress
   attachment point's own diagnostic location) despite opening earlier.  */

void
profiles_open_suppress_attributes (tree attrs, location_t start)
{
  vec<unsigned> frame = vNULL;

  for (tree attr = lookup_attribute ("profiles", "suppress", attrs);
       attr; attr = lookup_attribute ("profiles", "suppress",
				      TREE_CHAIN (attr)))
    {
      tree args = TREE_VALUE (attr);
      if (args == error_mark_node)
	continue;
      tree name = TREE_VALUE (args);
      tree rule = TREE_PURPOSE (args);
      const char *profile_name = IDENTIFIER_POINTER (name);

      unsigned bit = profiles_lookup (profile_name);
      if (!bit)
	{
	  error_at (start, "unknown profile %qs", profile_name);
	  continue;
	}
      if (rule && !profiles_valid_subrule_p (bit, TREE_STRING_POINTER (rule)))
	{
	  error_at (start, "profile %qs has no sub-rule %qs to suppress",
		    profile_name, TREE_STRING_POINTER (rule));
	  continue;
	}

      profiles_suppression s;
      s.profile_bit = bit;
      s.start = start;
      s.end = start;
      s.open = true;
      frame.safe_push (profiles_suppressions.length ());
      profiles_suppressions.safe_push (s);
    }

  profiles_open_suppression_frames.safe_push (frame);
}

void
profiles_open_function_suppressions (tree fndecl)
{
  profiles_open_suppress_attributes (DECL_ATTRIBUTES (fndecl),
				     DECL_SOURCE_LOCATION (fndecl));
}

bool
profiles_decl_suppressed_p (tree decl, const char *profile_name)
{
  unsigned bit = profiles_lookup (profile_name);
  if (!bit || !decl)
    return false;
  for (tree attr = lookup_attribute ("profiles", "suppress",
				     DECL_ATTRIBUTES (decl));
       attr; attr = lookup_attribute ("profiles", "suppress",
				      TREE_CHAIN (attr)))
    {
      tree args = TREE_VALUE (attr);
      if (args == error_mark_node)
	continue;
      tree name = TREE_VALUE (args);
      if (name && profiles_lookup (IDENTIFIER_POINTER (name)) == bit)
	return true;
    }
  return false;
}

/* The other half of profiles_open_function_suppressions above --
   called from finish_function (decl.cc) once the function's own body
   is fully parsed and END (input_location at that point) is finally
   known. Pops this function's own frame (the innermost still-open
   one, matching how function bodies themselves nest) and pins down
   the real END, closing out every range that function's own call to
   profiles_open_function_suppressions opened.  */

void
profiles_close_function_suppressions (location_t end)
{
  vec<unsigned> frame = profiles_open_suppression_frames.pop ();
  for (unsigned i = 0; i < frame.length (); ++i)
    {
      profiles_suppression &s = profiles_suppressions[frame[i]];
      s.end = end;
      s.open = false;
    }
  frame.release ();
}

/* Shared by cp_finish_decl (decl.cc, for a declaration) and
   cp_parser_statement (parser.cc, for an ordinary statement): walk
   every '[[profiles::suppress(profile)]]' in ATTRS and register
   [START, END] as suppressed for each one's named profile.  The paper
   itself (P3589) states a suppression attribute's dominion is granted
   equally to "a declaration or statement" it appertains to -- this is
   the one place both call sites' identical loop lives, so they can't
   drift apart from each other or from that wording.

   TREE_VALUE (attr) is skipped whenever it is error_mark_node: a
   malformed argument list (e.g. a 'rule:' the parser couldn't make
   sense of) that cp_parser_profiles_attribute_args already diagnosed
   and marked at parse time -- nothing left to register here.  */

void
profiles_process_suppress_attributes (tree attrs, location_t start,
				       location_t end)
{
  for (tree attr = lookup_attribute ("profiles", "suppress", attrs);
       attr; attr = lookup_attribute ("profiles", "suppress",
				      TREE_CHAIN (attr)))
    {
      tree args = TREE_VALUE (attr);
      if (args == error_mark_node)
	continue;
      tree name = TREE_VALUE (args);
      tree rule = TREE_PURPOSE (args);
      profiles_register_suppression (IDENTIFIER_POINTER (name),
				     rule ? TREE_STRING_POINTER (rule) : NULL,
				     start, end);
    }
}

/* True if LOC falls within [START, END] of some registered
   profiles::suppress range for BIT (comparing (file, line, column)
   triples directly -- there is no libcpp include-chain to walk the
   way profiles_spelling_exempt_p needs, since a suppress range is
   always within a single file by construction).  profiles::suppress's
   own "dominion" is lexical -- the one declaration/statement it's
   attached to -- not an interval reaching into later, unrelated code
   the way profiles::exempt's header-based exemption is.  */

static bool
profiles_suppressed_at_p (unsigned bit, location_t loc)
{
  if (profiles_suppressions.is_empty ())
    return false;

  expanded_location eloc = expand_location (loc);
  if (!eloc.file)
    return false;

  for (unsigned i = 0; i < profiles_suppressions.length (); ++i)
    {
      const profiles_suppression &s = profiles_suppressions[i];
      if (s.profile_bit != bit)
	continue;
      expanded_location s_start = expand_location (s.start);
      if (!s_start.file || strcmp (s_start.file, eloc.file) != 0)
	continue;
      if (!(eloc.line > s_start.line
	    || (eloc.line == s_start.line && eloc.column >= s_start.column)))
	continue;
      /* An open (still-being-parsed) function-level suppression has no
	 usable END yet -- but every location checked while it's open is,
	 by construction, still inside that same function's own body, so
	 it's covered regardless.  */
      if (s.open)
	return true;
      expanded_location s_end = expand_location (s.end);
      if (!s_end.file || strcmp (s_end.file, eloc.file) != 0)
	continue;
      if (eloc.line < s_end.line
	  || (eloc.line == s_end.line && eloc.column <= s_end.column))
	return true;
    }
  return false;
}

bool
profiles_header_exempt_p (location_t loc, const char *profile_name)
{
  unsigned bit = profiles_lookup (profile_name);
  if (!bit)
    return false;

  /* System headers -- anything reached via '-isystem'/the compiler's
     own built-in library search path, or explicitly marked with
     '#pragma GCC system_header' (which every libstdc++ header carries,
     conditionally on _GLIBCXX_SYSHDR) -- are auto-exempt from every
     profile, unconditionally, with no explicit profiles::exempt
     needed. Until the standard library itself is annotated (see the
     profiles plan's own Phase 7b "shared prerequisite" note), a
     profile that couldn't compile any translation unit including so
     much as <vector> would be useless in practice, and every user of
     the profile would otherwise need to rediscover and hand-write the
     same library-header exemption list d4324-profiles-invalidation-
     no-dangling-ok.C used to need. User code is essentially never a
     system header, so this can't accidentally exempt anything the
     user actually wrote -- and if it genuinely is (an embedded/vendor
     header a user wants checked anyway), an explicit profiles::exempt
     list still only ever ADDS exemptions, never removes this one; a
     user who wants their own system-header-flagged code checked
     should stop marking it as a system header, not fight this
     default.  */
  if (in_system_header_at (loc))
    return true;

  /* An explicit profiles::suppress on the enclosing declaration --
     see profiles_suppressed_at_p's own comment for what "enclosing"
     means here.  */
  if (profiles_suppressed_at_p (bit, loc))
    return true;

  if (profiles_exemptions.is_empty ())
    return false;

  const char *resolved_path = LOCATION_FILE (loc);
  if (!resolved_path)
    return false;

  if (profiles_spelling_exempt_p (bit, resolved_path))
    return true;

  /* Transitive: an exemption named against one header (e.g. <vector>)
     must also cover every file THAT header transitively #includes
     (bits/stl_vector.h, bits/stl_algobase.h, ...) -- otherwise
     exempting a legacy umbrella header would stop being useful the
     moment the diagnostic's own location is inside one of that
     header's implementation-detail files rather than the umbrella
     file itself, which is exactly the case this attribute exists to
     cover. Walk from LOC's own ordinary map up through each
     #include's own "included from" location (linemap_included_from),
     to the file that did the including, checking THAT file's own
     spelling in turn, all the way to the main file (included_from ==
     0) -- same idiom module.cc's own remap code already uses to walk
     this exact chain.  linemap_lookup can return a MACRO map (e.g.
     LOC is inside a macro-expanded declarator -- confirmed directly:
     a libstdc++ FUNCTION_DECL declared through a feature-test macro
     like '_GLIBCXX_TO_STRING_CONSTEXPR' can have exactly this kind of
     DECL_SOURCE_LOCATION), and linemap_check_ordinary hard-asserts
     its argument is NOT one -- resolve through every macro expansion
     down to the real spelling location first so this chain-walk always
     has an ordinary map to start from, the same way in_system_header_
     at/LOCATION_FILE above already cope with a macro location
     transparently.  */
  location_t spelling_loc
    = linemap_resolve_location (line_table, loc, LRK_SPELLING_LOCATION,
				 NULL);
  const line_map_ordinary *cur
    = linemap_check_ordinary (linemap_lookup (line_table, spelling_loc));
  if (!cur)
    return false;

  for (;;)
    {
      location_t from = linemap_included_from (cur);
      if (from == 0)
	return false;
      cur = linemap_check_ordinary (linemap_lookup (line_table, from));
      if (!cur)
	return false;
      const char *ancestor_path = ORDINARY_MAP_FILE_NAME (cur);
      if (ancestor_path && profiles_spelling_exempt_p (bit, ancestor_path))
	return true;
    }
}

bool
profiles_diagnostic_exempt_p (location_t loc, tree fndecl,
			       const char *profile_name)
{
  if (profiles_header_exempt_p (loc, profile_name))
    return true;
  if (fndecl && profiles_header_exempt_p (DECL_SOURCE_LOCATION (fndecl),
					  profile_name))
    return true;
  if (fndecl && DECL_CLASS_SCOPE_P (fndecl))
    {
      unsigned bit = profiles_lookup (profile_name);
      if (bit)
	for (tree a = TYPE_ATTRIBUTES (DECL_CONTEXT (fndecl)); a;
	     a = TREE_CHAIN (a))
	  if (get_attribute_namespace (a) == profiles_identifier
	      && is_attribute_p ("suppress", get_attribute_name (a))
	      && TREE_VALUE (a) && TREE_VALUE (a) != error_mark_node)
	    {
	      tree name_id = TREE_VALUE (TREE_VALUE (a));
	      if (name_id && profiles_lookup (IDENTIFIER_POINTER (name_id)) == bit)
		return true;
	    }
    }
  return false;
}

#include "gt-cp-profiles.h"
