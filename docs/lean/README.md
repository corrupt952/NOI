# Formal Verification (Lean 4)

> **License**: This documentation and accompanying Lean 4 proofs are dedicated to the public domain under [CC0 1.0 Universal](../../LICENSE-CC0).

The files in this directory are self-contained Lean 4 (`import Init` only — zero Mathlib, zero `sorry`, zero custom axioms) formal proofs verifying the core algebraic foundations used in **NOI v1.0** (`include/noi.h`).

| File | Verified Components in NOI v1.0 |
| :--- | :--- |
| [`CosetNoiseSplit.lean`](CosetNoiseSplit.lean) | Centered Coset Split bijectivity and canonical residue bounds |
| [`Mod2BAndOrthogonalLift.lean`](Mod2BAndOrthogonalLift.lean) | $\mathrm{Mod}\text{-}2^B$ ring prediction bijectivity (zero bit-width expansion) and zero-$\Delta$ orthogonal integer transforms |

To check any file locally with Lean 4:

```sh
lean docs/lean/CosetNoiseSplit.lean
```
