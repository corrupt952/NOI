import Init

/-!
# NOI Formal Verification: Mod-2^B Ring Prediction & Zero-Delta Orthogonal Lifting

Formally verified in Lean 4.36.0 (`import Init` only, zero `sorry`, zero custom axioms):
1. **Modulo-2^B Ring Prediction Bijectivity (`modPow2_predict_bijective`)**:
   Lossless prediction over `ℤ/2^Bℤ` (`Fin (2^B)`) is an exact two-sided bijection
   with zero bit-width expansion (8-bit stays strictly 8-bit, 16-bit stays strictly 16-bit).
2. **Zero-Δ Orthogonal Integer S-Transform / Haar Lifting (`sTransform_bijective`, `haar_orthogonal_zero_delta`)**:
   Exact two-sided integer bijectivity on `Int × Int`, plus exact rational orthogonality,
   `|det| = 1`, and squared-norm product `(1/2) * 2 = 1` (Hadamard gap `Δ = 0`).
3. **Orthogonal Zero-Δ Color Transform `YCoCg-3` (`ycocg3_bijective`, `ycocg3_orthogonal_det1`)**:
   Exact two-sided integer bijectivity on `Int × Int × Int`, plus pairwise rational
   orthogonality, `det = 1`, and squared-norm product `(1/3) * 2 * (3/2) = 1` (`Δ = 0`),
   contrasted against `YCoCg-R`'s non-orthogonal product `9/8 > 1` (`ycocgR_strictly_suboptimal`).
4. **Block Random-Access Framing Bounds (`framing_overhead_bounds`, `framing_block_size_threshold`)**:
   Exact rational bounds showing `4 × 4` blocks exceed `1` bpp (`19.5 / 16 > 1`),
   whereas `32 × 32` blocks stay strictly below `0.02` bpp (`20 / 1024 < 1 / 50`),
   with `B = 32` as the exact minimum integer block side achieving `< 1/50` bpp worst-case.
-/

namespace NOI.Proofs.Mod2BAndOrthogonalLift

/-! ## 1. Modulo-2^B Ring Prediction Bijectivity (`ℤ/2^Bℤ`) -/

/-- Modular residual encoder on `Fin (2^B)` for arbitrary context `z` and predictor `f`. -/
def modPow2Predict {Z : Type} (B : Nat) (f : Z → Nat) (z : Z) (x : Fin (2 ^ B)) : Fin (2 ^ B) :=
  ⟨(x.val + 2 ^ B - f z % 2 ^ B) % 2 ^ B, Nat.mod_lt _ (Nat.pow_pos (by decide))⟩

/-- Modular residual decoder on `Fin (2^B)` for arbitrary context `z` and predictor `f`. -/
def modPow2Reconstruct {Z : Type} (B : Nat) (f : Z → Nat) (z : Z) (e : Fin (2 ^ B)) : Fin (2 ^ B) :=
  ⟨(e.val + f z % 2 ^ B) % 2 ^ B, Nat.mod_lt _ (Nat.pow_pos (by decide))⟩

/-- Left inverse: decoding an encoded residual recovers `x` identically on `Fin (2^B)`. -/
theorem modPow2_reconstruct_predict {Z : Type} (B : Nat) (f : Z → Nat) (z : Z) (x : Fin (2 ^ B)) :
    modPow2Reconstruct B f z (modPow2Predict B f z x) = x := by
  apply Fin.ext
  unfold modPow2Reconstruct modPow2Predict
  dsimp only
  have hm : 0 < 2 ^ B := Nat.pow_pos (by decide)
  have hx : x.val < 2 ^ B := x.isLt
  have hp : f z % 2 ^ B < 2 ^ B := Nat.mod_lt _ hm
  by_cases hxp : f z % 2 ^ B ≤ x.val
  · have h1 : x.val + 2 ^ B - f z % 2 ^ B = (x.val - f z % 2 ^ B) + 2 ^ B := by omega
    have hlt : x.val - f z % 2 ^ B < 2 ^ B := by omega
    rw [h1, Nat.add_mod_right, Nat.mod_eq_of_lt hlt]
    have h2 : x.val - f z % 2 ^ B + f z % 2 ^ B = x.val := by omega
    rw [h2, Nat.mod_eq_of_lt hx]
  · have h1 : x.val + 2 ^ B - f z % 2 ^ B < 2 ^ B := by omega
    rw [Nat.mod_eq_of_lt h1]
    have h2 : x.val + 2 ^ B - f z % 2 ^ B + f z % 2 ^ B = x.val + 2 ^ B := by omega
    rw [h2, Nat.add_mod_right, Nat.mod_eq_of_lt hx]

/-- Right inverse: encoding a decoded value recovers `e` identically on `Fin (2^B)`. -/
theorem modPow2_predict_reconstruct {Z : Type} (B : Nat) (f : Z → Nat) (z : Z) (e : Fin (2 ^ B)) :
    modPow2Predict B f z (modPow2Reconstruct B f z e) = e := by
  apply Fin.ext
  unfold modPow2Predict modPow2Reconstruct
  dsimp only
  have hm : 0 < 2 ^ B := Nat.pow_pos (by decide)
  have he : e.val < 2 ^ B := e.isLt
  have hp : f z % 2 ^ B < 2 ^ B := Nat.mod_lt _ hm
  by_cases hep : e.val + f z % 2 ^ B < 2 ^ B
  · rw [Nat.mod_eq_of_lt hep]
    have h1 : e.val + f z % 2 ^ B + 2 ^ B - f z % 2 ^ B = e.val + 2 ^ B := by omega
    rw [h1, Nat.add_mod_right, Nat.mod_eq_of_lt he]
  · have h1 : e.val + f z % 2 ^ B = (e.val + f z % 2 ^ B - 2 ^ B) + 2 ^ B := by omega
    have hlt : e.val + f z % 2 ^ B - 2 ^ B < 2 ^ B := by omega
    rw [h1, Nat.add_mod_right, Nat.mod_eq_of_lt hlt]
    have h2 : e.val + f z % 2 ^ B - 2 ^ B + 2 ^ B - f z % 2 ^ B = e.val := by omega
    rw [h2, Nat.mod_eq_of_lt he]

/-- Two-sided bijectivity of modulo-`2^B` ring prediction on `Fin (2^B)` with zero bit-width expansion. -/
theorem modPow2_predict_bijective {Z : Type} (B : Nat) (f : Z → Nat) (z : Z) :
    (∀ x : Fin (2 ^ B), modPow2Reconstruct B f z (modPow2Predict B f z x) = x) ∧
    (∀ e : Fin (2 ^ B), modPow2Predict B f z (modPow2Reconstruct B f z e) = e) :=
  ⟨modPow2_reconstruct_predict B f z, modPow2_predict_reconstruct B f z⟩


/-! ## 2. Zero-Δ Orthogonal Integer S-Transform / Haar Lifting -/

/-- Forward integer S-transform (reversible Haar lifting) using exact floor division `Int.ediv`. -/
def sTransformFwd (xy : Int × Int) : Int × Int :=
  let d := xy.1 - xy.2
  let s := xy.2 + Int.ediv d 2
  (s, d)

/-- Inverse integer S-transform. -/
def sTransformInv (sd : Int × Int) : Int × Int :=
  let y := sd.1 - Int.ediv sd.2 2
  let x := y + sd.2
  (x, y)

/-- Left inverse of the integer S-transform on `Int × Int`. -/
theorem sTransform_inv_fwd (xy : Int × Int) : sTransformInv (sTransformFwd xy) = xy := by
  cases xy with
  | mk x y =>
    unfold sTransformFwd sTransformInv
    dsimp only
    ext <;> omega

/-- Right inverse of the integer S-transform on `Int × Int`. -/
theorem sTransform_fwd_inv (sd : Int × Int) : sTransformFwd (sTransformInv sd) = sd := by
  cases sd with
  | mk s d =>
    unfold sTransformFwd sTransformInv
    dsimp only
    have hd : s - Int.ediv d 2 + d - (s - Int.ediv d 2) = d := by omega
    rw [hd]
    ext <;> omega

/-- Two-sided bijectivity of the integer S-transform on `Int × Int`. -/
theorem sTransform_bijective :
    (∀ xy : Int × Int, sTransformInv (sTransformFwd xy) = xy) ∧
    (∀ sd : Int × Int, sTransformFwd (sTransformInv sd) = sd) :=
  ⟨sTransform_inv_fwd, sTransform_fwd_inv⟩

/-- 2D rational vector operations for Haar analysis row verification. -/
abbrev Vec2 := Rat × Rat

def dot2 (u v : Vec2) : Rat :=
  u.1 * v.1 + u.2 * v.2

def normSq2 (u : Vec2) : Rat :=
  dot2 u u

def det2 (r1 r2 : Vec2) : Rat :=
  r1.1 * r2.2 - r1.2 * r2.1

/-- Rational analysis rows of the S-transform / Haar lifting: `s = (x + y)/2`, `d = x - y`. -/
def haarRowS : Vec2 := (1 / 2, 1 / 2)
def haarRowD : Vec2 := (1, -1)

/-- Exact orthogonality, `|det| = 1`, and unit Hadamard ratio (`Δ = 0`) of the Haar analysis matrix. -/
theorem haar_orthogonal_zero_delta :
    dot2 haarRowS haarRowD = 0 ∧
    det2 haarRowS haarRowD = -1 ∧
    (det2 haarRowS haarRowD).abs = 1 ∧
    normSq2 haarRowS = 1 / 2 ∧
    normSq2 haarRowD = 2 ∧
    normSq2 haarRowS * normSq2 haarRowD = 1 ∧
    normSq2 haarRowS * normSq2 haarRowD = (det2 haarRowS haarRowD) * (det2 haarRowS haarRowD) := by
  decide +kernel


/-! ## 3. Orthogonal Zero-Δ Color Transform `YCoCg-3` -/

/-- Forward integer `YCoCg-3` lifting transform on `Int × Int × Int` using `Int.ediv`. -/
def ycocg3Fwd (rgb : Int × Int × Int) : Int × Int × Int :=
  let (r, g, b) := rgb
  let co := r - b
  let t  := b + Int.ediv co 2
  let cg := g - t
  let y  := t + Int.ediv cg 3
  (y, co, cg)

/-- Inverse integer `YCoCg-3` lifting transform on `Int × Int × Int`. -/
def ycocg3Inv (ycocg : Int × Int × Int) : Int × Int × Int :=
  let (y, co, cg) := ycocg
  let t := y - Int.ediv cg 3
  let g := cg + t
  let b := t - Int.ediv co 2
  let r := b + co
  (r, g, b)

/-- Left inverse of `YCoCg-3` on `Int × Int × Int`. -/
theorem ycocg3_inv_fwd (rgb : Int × Int × Int) : ycocg3Inv (ycocg3Fwd rgb) = rgb := by
  rcases rgb with ⟨r, g, b⟩
  unfold ycocg3Fwd ycocg3Inv
  dsimp only
  have ht : b + Int.ediv (r - b) 2 + Int.ediv (g - (b + Int.ediv (r - b) 2)) 3 -
            Int.ediv (g - (b + Int.ediv (r - b) 2)) 3 = b + Int.ediv (r - b) 2 := by omega
  rw [ht]
  have hb : b + Int.ediv (r - b) 2 - Int.ediv (r - b) 2 = b := by omega
  rw [hb]
  have hg : g - (b + Int.ediv (r - b) 2) + (b + Int.ediv (r - b) 2) = g := by omega
  have hr : b + (r - b) = r := by omega
  rw [hg, hr]

/-- Right inverse of `YCoCg-3` on `Int × Int × Int`. -/
theorem ycocg3_fwd_inv (ycocg : Int × Int × Int) : ycocg3Fwd (ycocg3Inv ycocg) = ycocg := by
  rcases ycocg with ⟨y, co, cg⟩
  unfold ycocg3Fwd ycocg3Inv
  dsimp only
  have hco : y - Int.ediv cg 3 - Int.ediv co 2 + co - (y - Int.ediv cg 3 - Int.ediv co 2) = co := by
    omega
  rw [hco]
  have ht : y - Int.ediv cg 3 - Int.ediv co 2 + Int.ediv co 2 = y - Int.ediv cg 3 := by omega
  rw [ht]
  have hcg : cg + (y - Int.ediv cg 3) - (y - Int.ediv cg 3) = cg := by omega
  rw [hcg]
  have hy : y - Int.ediv cg 3 + Int.ediv cg 3 = y := by omega
  rw [hy]

/-- Two-sided bijectivity of integer `YCoCg-3` on `Int × Int × Int`. -/
theorem ycocg3_bijective :
    (∀ rgb : Int × Int × Int, ycocg3Inv (ycocg3Fwd rgb) = rgb) ∧
    (∀ ycocg : Int × Int × Int, ycocg3Fwd (ycocg3Inv ycocg) = ycocg) :=
  ⟨ycocg3_inv_fwd, ycocg3_fwd_inv⟩

/-- 3D rational vector operations for color-transform analysis matrix verification. -/
abbrev Vec3 := Rat × Rat × Rat

def dot3 (u v : Vec3) : Rat :=
  u.1 * v.1 + u.2.1 * v.2.1 + u.2.2 * v.2.2

def normSq3 (u : Vec3) : Rat :=
  dot3 u u

def det3 (r1 r2 r3 : Vec3) : Rat :=
  r1.1 * (r2.2.1 * r3.2.2 - r2.2.2 * r3.2.1) -
  r1.2.1 * (r2.1 * r3.2.2 - r2.2.2 * r3.1) +
  r1.2.2 * (r2.1 * r3.2.1 - r2.2.1 * r3.1)

/-- Rational analysis rows of `YCoCg-3`. -/
def ycocg3RowY  : Vec3 := (1 / 3, 1 / 3, 1 / 3)
def ycocg3RowCo : Vec3 := (1, 0, -1)
def ycocg3RowCg : Vec3 := (-1 / 2, 1, -1 / 2)

/-- Exact pairwise orthogonality, `det = 1`, and unit squared-norm product (`Δ = 0`) of `YCoCg-3`. -/
theorem ycocg3_orthogonal_det1 :
    dot3 ycocg3RowY ycocg3RowCo = 0 ∧
    dot3 ycocg3RowY ycocg3RowCg = 0 ∧
    dot3 ycocg3RowCo ycocg3RowCg = 0 ∧
    det3 ycocg3RowY ycocg3RowCo ycocg3RowCg = 1 ∧
    normSq3 ycocg3RowY = 1 / 3 ∧
    normSq3 ycocg3RowCo = 2 ∧
    normSq3 ycocg3RowCg = 3 / 2 ∧
    normSq3 ycocg3RowY * normSq3 ycocg3RowCo * normSq3 ycocg3RowCg = 1 := by
  decide +kernel

/-- Companion comparison: standard `YCoCg-R` has luma row `(1/4, 1/2, 1/4)`, which is non-orthogonal
    to `Cg` (`dot = 1/4 ≠ 0`) and yields squared-norm product `9/8 > 1` (`Δ > 0`). -/
def ycocgRRowY : Vec3 := (1 / 4, 1 / 2, 1 / 4)

theorem ycocgR_strictly_suboptimal :
    det3 ycocgRRowY ycocg3RowCo ycocg3RowCg = 1 ∧
    dot3 ycocgRRowY ycocg3RowCg = 1 / 4 ∧
    normSq3 ycocgRRowY * normSq3 ycocg3RowCo * normSq3 ycocg3RowCg = 9 / 8 ∧
    (1 : Rat) < normSq3 ycocgRRowY * normSq3 ycocg3RowCo * normSq3 ycocg3RowCg := by
  decide +kernel


/-! ## 4. Block Random-Access Framing Bounds -/

/-- Theoretical 16-bit index lower-bound model: 4-bit padding, 3.5-bit average padding,
    and a 16-bit block index entry per `B × B` random-access block. -/
def alignBitsWorst : Rat := 4
def alignBitsAvg   : Rat := 7 / 2
def indexBits16    : Rat := 16

/-- Actual NOI v1.0 container framing parameters (`include/noi.h`):
    32-bit flat directory entry per `32 × 32` tile plus up to 7 trailing alignment bits
    per byte-aligned bitstream (`4` streams for Gray8/Gray16, `3` for RGB8, `4` for RGBA8 VAR_A). -/
def indexBits32      : Rat := 32
def alignBitsByteMax : Rat := 7

/-- Framing overhead in bits per pixel (bpp) for a `B × B` block. -/
def framingBpp (totalBits : Rat) (B : Nat) : Rat :=
  totalBits / ((B * B : Nat) : Rat)

/-- Exact rational framing bounds:
    - `B = 4` (`N = 16`): `19.5 / 16 = 39/32 > 1` bpp (and `20 / 16 > 1` bpp) — unviable.
    - `B = 32` (`N = 1024`): `20 / 1024 = 5/256 < 1/50` bpp (`< 0.02` bpp) — negligible. -/
theorem framing_overhead_bounds :
    alignBitsWorst + indexBits16 = 20 ∧
    alignBitsAvg + indexBits16 = 39 / 2 ∧
    framingBpp (alignBitsAvg + indexBits16) 4 > 1 ∧
    framingBpp (alignBitsWorst + indexBits16) 4 > 1 ∧
    framingBpp (alignBitsWorst + indexBits16) 32 < 1 / 50 ∧
    framingBpp (alignBitsAvg + indexBits16) 32 < 1 / 50 := by
  decide +kernel

/-- Exact integer threshold: `20 / B^2 < 1 / 50` (i.e. `1000 < B^2`) holds iff `B ≥ 32`. -/
theorem framing_block_size_threshold (B : Nat) : 1000 < B * B ↔ 32 ≤ B := by
  constructor
  · intro h
    match Nat.lt_or_ge B 32 with
    | Or.inl hlt =>
      have hle : B ≤ 31 := by omega
      have hsq : B * B ≤ 31 * 31 := Nat.mul_le_mul hle hle
      omega
    | Or.inr hge => exact hge
  · intro h
    have hsq : 32 * 32 ≤ B * B := Nat.mul_le_mul h h
    omega

/-- Exact NOI v1.0 framing bounds for `32 × 32` tiles:
    - Flat 32-bit directory entry alone: `32 / 1024 = 1 / 32` bpp (`0.03125` bpp).
    - Directory + 4 byte-aligned streams (worst-case 7-bit pad each): `(32 + 28) / 1024 = 15 / 256 < 1 / 16` bpp.
    - Directory + 3 byte-aligned streams (RGB8): `(32 + 21) / 1024 = 53 / 1024 < 1 / 16` bpp. -/
theorem noi_v1_framing_bounds :
    framingBpp indexBits32 32 = 1 / 32 ∧
    framingBpp (indexBits32 + 4 * alignBitsByteMax) 32 = 15 / 256 ∧
    framingBpp (indexBits32 + 4 * alignBitsByteMax) 32 < 1 / 16 ∧
    framingBpp (indexBits32 + 3 * alignBitsByteMax) 32 < 1 / 16 := by
  decide +kernel

end NOI.Proofs.Mod2BAndOrthogonalLift

/-! ## 5. Axiom Audit (`#print axioms`) -/

#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.noi_v1_framing_bounds

#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.modPow2_predict_bijective
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.sTransform_bijective
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.haar_orthogonal_zero_delta
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.ycocg3_bijective
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.ycocg3_orthogonal_det1
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.ycocgR_strictly_suboptimal
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.framing_overhead_bounds
#print axioms NOI.Proofs.Mod2BAndOrthogonalLift.framing_block_size_threshold
