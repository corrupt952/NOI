# Formal Verification (Lean 4)

> **License**: This documentation and accompanying Lean 4 proofs are dedicated to the public domain under [CC0 1.0 Universal](../../LICENSE-CC0).

The files in this directory are self-contained Lean 4 (`import Init` only — zero Mathlib, zero `sorry`, zero custom axioms) formal proofs verifying the core algebraic foundations used in **NOI v1.0** (`include/noi.h`).

> **Verification Scope**: These proofs verify mathematical-integer (`Int`/`Nat`) bijectivity, modular-ring prediction invertibility, rational orthogonality, and exact framing-overhead bounds. Both files also retain comparative/exploratory foundation theorems not used directly in the NOI v1.0 bitstream (`rbLiftFwd` in `CosetNoiseSplit.lean`; `sTransformFwd`/`haar_orthogonal_zero_delta`, `ycocgR_strictly_suboptimal`, and the 16-bit index lower bound `framing_overhead_bounds` in `Mod2BAndOrthogonalLift.lean`). MED traversal, ZigZag, Exp-Golomb, static prefix LUTs, `noi_floor_div3`, fixed-width integer bounds, and malformed-input safety in `include/noi.h` are verified by `tests/test_noi.c` (including ASan/UBSan).

| File | Verified NOI v1.0 Primitives |
| :--- | :--- |
| [`CosetNoiseSplit.lean`](CosetNoiseSplit.lean) | Centered Coset Split bijectivity (both signed residue `centeredDivMod` and stored unsigned residue `centeredDivModUnsigned` matching `noi_encode_block8x8` / `noi_coset_rec`) and canonical residue bounds |
| [`Mod2BAndOrthogonalLift.lean`](Mod2BAndOrthogonalLift.lean) | $\mathrm{Mod}\text{-}2^B$ ring prediction bijectivity (`modPow2_predict_bijective`), integer `YCoCg-3` bijectivity and rational orthogonality ($\Delta = 0$), and NOI v1.0 `32 × 32` framing-overhead bounds (`noi_v1_framing_bounds`) |

To check any file locally with Lean 4:

```sh
lean docs/lean/CosetNoiseSplit.lean
```
