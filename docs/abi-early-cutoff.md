# Why leancc has no "ABI early cutoff" mode

*Status: investigated for v0.1 and rejected. Reproduce with `experiments/abi-early-cutoff.sh`.*

## The idea

Most edits to a Lean project change a proof, not a statement. If a cache keyed each imported
module by its *interface* (declarations and types, with proof bodies left out) instead of its exact
`.olean` bytes, a proof-only edit in `A` would let every dependent of `A` come straight from the cache
instead of being recompiled. In a deep import graph that is the difference between one compile and
hundreds.

The question is whether this is sound on **stock** Lean, with no compiler patches.

## The experiment

`A.lean` <- `B.lean` <- `C.lean`. Build all three with stock Lake, then change *only proof bodies*
in `A`: same theorem statements, same definitions. One proof switches from `omega` to `simp`, one
from a term to `Classical.byContradiction`, and one becomes `sorry`. Rebuild with stock Lake (the
honest result), then put the old `B.olean` back, which is what an interface-keyed cache would serve,
and recompile only `C` against (new `A`, cached `B`).

Results on Lean **v4.35.0** and **v4.37.0-rc2** (the same on both except where noted):

| check | result |
|---|---|
| `A.olean` changes under a proof-only edit | yes |
| `C` elaborates against (new `A`, cached `B`) | yes |
| `leanchecker --fresh Demo.C` on (new `A`, cached `B`, `C`) | **passes** |
| `B.ilean`, `B.c` identical when rebuilt against new `A` | yes |
| `B.olean` identical when rebuilt against new `A` | **no**: the rebuilt one additionally contains `sorryAx` (v4.35.0 also `Classical.choice`) |
| `C.olean` identical to an honest rebuild | **no** |
| `#print axioms c3` in `C` | cached path: the old proof's axioms (`[propext, Quot.sound]` on v4.35.0); honest rebuild: **`[sorryAx]`** |

## Why

Both toolchains register `Lean.exportedAxiomsExt` (`Lean/Util/CollectAxioms.lean`). When a module's
`.olean` is written, the transitive axiom set of every exported declaration is computed and stored
in it, and downstream `collectAxioms` (which backs `#print axioms`) reads those stored sets instead
of walking imported proof bodies: "axiom collection never crosses module boundaries".

So `B.olean` *does* depend on `A`'s proof bodies, through the axioms they use. Reusing a `B.olean`
built against an older `A` keeps the kernel happy, since every statement is still proved, which is
exactly what `leanchecker --fresh` checks. But the axiom metadata it carries is stale, and anything
downstream that asks which axioms a theorem depends on gets the wrong answer. The experiment shows
the worst case: a `sorry` introduced upstream disappears from downstream `#print axioms` output,
the standard way to check that a development is sorry-free.

## Conclusion

An interface-keyed mode on stock Lean is either

* **unsound** for axiom reporting (key on declarations and types only), or
* no longer **tiny and clean** (key on everything except proof terms, which means parsing
  version-specific `.olean` object graphs, including the module system's multi-part files with
  cross-part pointers, and deciding which environment-extension entries are proof-derived).

`leanchecker --fresh` passing is not a sufficient correctness criterion, because it does not
validate this metadata. leancc v0.1 therefore keys every import by its exact content digest and is
bit-exact: a hit always produces the bytes the compiler would have produced. Real early cutoff
needs cooperation from the compiler, for example an interface hash that Lean itself writes next to
each `.olean`.
