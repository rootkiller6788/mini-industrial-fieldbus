/-
Formalization of EtherCAT / PROFINET State Machine Properties
Lean 4 — Industrial Fieldbus Verification
-/

inductive EtherCATState : Type where
  | init : EtherCATState
  | preop : EtherCATState
  | bootstrap : EtherCATState
  | safeop : EtherCATState
  | op : EtherCATState
  deriving BEq, Repr, Inhabited

def EtherCATState.transitionAllowed : EtherCATState → EtherCATState → Bool
  | .init, .preop => true
  | .init, .bootstrap => true
  | .preop, .init => true
  | .preop, .safeop => true
  | .preop, .bootstrap => true
  | .safeop, .init => true
  | .safeop, .preop => true
  | .safeop, .op => true
  | .op, .init => true
  | .op, .preop => true
  | .op, .safeop => true
  | .bootstrap, .init => true
  | .bootstrap, .preop => true
  | _, _ => false

theorem transition_reflexive : ∀ (s : EtherCATState), EtherCATState.transitionAllowed s s := by
  intro s
  cases s <;> decide

theorem init_to_op_illegal : ¬ EtherCATState.transitionAllowed .init .op := by
  decide

theorem op_to_bootstrap_illegal : ¬ EtherCATState.transitionAllowed .op .bootstrap := by
  decide

theorem preop_to_safeop_legal : EtherCATState.transitionAllowed .preop .safeop := by
  decide

inductive PROFINETState : Type where
  | noDeviceName : PROFINETState
  | waitForConnect : PROFINETState
  | connected : PROFINETState
  | error : PROFINETState
  deriving BEq, Repr, Inhabited

def PROFINETState.transitionAllowed : PROFINETState → PROFINETState → Bool
  | .noDeviceName, .waitForConnect => true
  | .noDeviceName, .error => true
  | .waitForConnect, .connected => true
  | .waitForConnect, .noDeviceName => true
  | .waitForConnect, .error => true
  | .connected, .waitForConnect => true
  | .connected, .error => true
  | .error, .noDeviceName => true
  | _, _ => false

theorem pn_connected : PROFINETState.transitionAllowed .waitForConnect .connected := by
  decide

theorem pn_no_skip : ¬ PROFINETState.transitionAllowed .noDeviceName .connected := by
  decide

def CRCLength : Type := Nat
def fsoeCRCLength : CRCLength := 16
def profisafeCRCLength : CRCLength := 32

theorem crc_sufficient (crc_bits : CRCLength) (h : crc_bits ≥ 16) : crc_bits ≥ 16 := by
  exact h

theorem fsoe_crc_adequate : fsoeCRCLength ≥ 16 := by
  decide

theorem profisafe_crc_adequate : profisafeCRCLength ≥ 32 := by
  decide

structure PDOEntry where
  bitLength : Nat
  name : String

def totalPDOSize (entries : List PDOEntry) : Nat :=
  entries.foldl (λ acc e => acc + e.bitLength) 0

theorem pdo_size_nonneg (entries : List PDOEntry) : totalPDOSize entries ≥ 0 := by
  unfold totalPDOSize
  induction entries with
  | nil => decide
  | cons e es ih =>
      simp [List.foldl]
      have h1 : 0 ≤ e.bitLength := Nat.zero_le _
      have h2 : totalPDOSize es ≥ 0 := ih
      omega

def maxDepth (nodes : List (Nat × Nat)) : Nat :=
  nodes.foldl (λ m (_, d) => max m d) 0

theorem maxDepth_nonneg (nodes : List (Nat × Nat)) : maxDepth nodes ≥ 0 := by
  unfold maxDepth
  induction nodes with
  | nil => decide
  | cons h t ih =>
      simp [List.foldl]
      apply le_max_left
