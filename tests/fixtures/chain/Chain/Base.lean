/-! A deliberately slow module (one to two seconds of `omega`), so that concurrent builds of
this project overlap on it. Everything else in the fixture imports it. -/

theorem slow_1 (a b c d : Nat) (h₁ : a + 1 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_2 (a b c d : Nat) (h₁ : a + 2 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_3 (a b c d : Nat) (h₁ : a + 3 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_4 (a b c d : Nat) (h₁ : a + 4 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_5 (a b c d : Nat) (h₁ : a + 5 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_6 (a b c d : Nat) (h₁ : a + 6 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_7 (a b c d : Nat) (h₁ : a + 7 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_8 (a b c d : Nat) (h₁ : a + 8 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_9 (a b c d : Nat) (h₁ : a + 9 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_10 (a b c d : Nat) (h₁ : a + 10 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_11 (a b c d : Nat) (h₁ : a + 11 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_12 (a b c d : Nat) (h₁ : a + 12 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_13 (a b c d : Nat) (h₁ : a + 13 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_14 (a b c d : Nat) (h₁ : a + 14 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_15 (a b c d : Nat) (h₁ : a + 15 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_16 (a b c d : Nat) (h₁ : a + 16 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_17 (a b c d : Nat) (h₁ : a + 17 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_18 (a b c d : Nat) (h₁ : a + 18 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_19 (a b c d : Nat) (h₁ : a + 19 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_20 (a b c d : Nat) (h₁ : a + 20 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_21 (a b c d : Nat) (h₁ : a + 21 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_22 (a b c d : Nat) (h₁ : a + 22 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_23 (a b c d : Nat) (h₁ : a + 23 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_24 (a b c d : Nat) (h₁ : a + 24 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_25 (a b c d : Nat) (h₁ : a + 25 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_26 (a b c d : Nat) (h₁ : a + 26 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_27 (a b c d : Nat) (h₁ : a + 27 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_28 (a b c d : Nat) (h₁ : a + 28 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_29 (a b c d : Nat) (h₁ : a + 29 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_30 (a b c d : Nat) (h₁ : a + 30 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_31 (a b c d : Nat) (h₁ : a + 31 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_32 (a b c d : Nat) (h₁ : a + 32 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_33 (a b c d : Nat) (h₁ : a + 33 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_34 (a b c d : Nat) (h₁ : a + 34 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_35 (a b c d : Nat) (h₁ : a + 35 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_36 (a b c d : Nat) (h₁ : a + 36 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_37 (a b c d : Nat) (h₁ : a + 37 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_38 (a b c d : Nat) (h₁ : a + 38 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_39 (a b c d : Nat) (h₁ : a + 39 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_40 (a b c d : Nat) (h₁ : a + 40 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_41 (a b c d : Nat) (h₁ : a + 41 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_42 (a b c d : Nat) (h₁ : a + 42 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_43 (a b c d : Nat) (h₁ : a + 43 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_44 (a b c d : Nat) (h₁ : a + 44 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_45 (a b c d : Nat) (h₁ : a + 45 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_46 (a b c d : Nat) (h₁ : a + 46 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_47 (a b c d : Nat) (h₁ : a + 47 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_48 (a b c d : Nat) (h₁ : a + 48 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_49 (a b c d : Nat) (h₁ : a + 49 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_50 (a b c d : Nat) (h₁ : a + 50 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_51 (a b c d : Nat) (h₁ : a + 51 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_52 (a b c d : Nat) (h₁ : a + 52 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_53 (a b c d : Nat) (h₁ : a + 53 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_54 (a b c d : Nat) (h₁ : a + 54 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_55 (a b c d : Nat) (h₁ : a + 55 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_56 (a b c d : Nat) (h₁ : a + 56 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_57 (a b c d : Nat) (h₁ : a + 57 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_58 (a b c d : Nat) (h₁ : a + 58 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_59 (a b c d : Nat) (h₁ : a + 59 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_60 (a b c d : Nat) (h₁ : a + 60 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_61 (a b c d : Nat) (h₁ : a + 61 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_62 (a b c d : Nat) (h₁ : a + 62 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_63 (a b c d : Nat) (h₁ : a + 63 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_64 (a b c d : Nat) (h₁ : a + 64 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_65 (a b c d : Nat) (h₁ : a + 65 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_66 (a b c d : Nat) (h₁ : a + 66 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_67 (a b c d : Nat) (h₁ : a + 67 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_68 (a b c d : Nat) (h₁ : a + 68 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_69 (a b c d : Nat) (h₁ : a + 69 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_70 (a b c d : Nat) (h₁ : a + 70 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_71 (a b c d : Nat) (h₁ : a + 71 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_72 (a b c d : Nat) (h₁ : a + 72 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_73 (a b c d : Nat) (h₁ : a + 73 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_74 (a b c d : Nat) (h₁ : a + 74 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_75 (a b c d : Nat) (h₁ : a + 75 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_76 (a b c d : Nat) (h₁ : a + 76 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_77 (a b c d : Nat) (h₁ : a + 77 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_78 (a b c d : Nat) (h₁ : a + 78 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_79 (a b c d : Nat) (h₁ : a + 79 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_80 (a b c d : Nat) (h₁ : a + 80 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_81 (a b c d : Nat) (h₁ : a + 81 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_82 (a b c d : Nat) (h₁ : a + 82 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_83 (a b c d : Nat) (h₁ : a + 83 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_84 (a b c d : Nat) (h₁ : a + 84 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_85 (a b c d : Nat) (h₁ : a + 85 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_86 (a b c d : Nat) (h₁ : a + 86 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_87 (a b c d : Nat) (h₁ : a + 87 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_88 (a b c d : Nat) (h₁ : a + 88 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_89 (a b c d : Nat) (h₁ : a + 89 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_90 (a b c d : Nat) (h₁ : a + 90 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_91 (a b c d : Nat) (h₁ : a + 91 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_92 (a b c d : Nat) (h₁ : a + 92 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_93 (a b c d : Nat) (h₁ : a + 93 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_94 (a b c d : Nat) (h₁ : a + 94 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_95 (a b c d : Nat) (h₁ : a + 95 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_96 (a b c d : Nat) (h₁ : a + 96 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_97 (a b c d : Nat) (h₁ : a + 97 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_98 (a b c d : Nat) (h₁ : a + 98 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_99 (a b c d : Nat) (h₁ : a + 99 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_100 (a b c d : Nat) (h₁ : a + 100 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_101 (a b c d : Nat) (h₁ : a + 101 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_102 (a b c d : Nat) (h₁ : a + 102 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_103 (a b c d : Nat) (h₁ : a + 103 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_104 (a b c d : Nat) (h₁ : a + 104 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_105 (a b c d : Nat) (h₁ : a + 105 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_106 (a b c d : Nat) (h₁ : a + 106 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_107 (a b c d : Nat) (h₁ : a + 107 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_108 (a b c d : Nat) (h₁ : a + 108 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_109 (a b c d : Nat) (h₁ : a + 109 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_110 (a b c d : Nat) (h₁ : a + 110 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_111 (a b c d : Nat) (h₁ : a + 111 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_112 (a b c d : Nat) (h₁ : a + 112 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_113 (a b c d : Nat) (h₁ : a + 113 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_114 (a b c d : Nat) (h₁ : a + 114 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_115 (a b c d : Nat) (h₁ : a + 115 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_116 (a b c d : Nat) (h₁ : a + 116 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_117 (a b c d : Nat) (h₁ : a + 117 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_118 (a b c d : Nat) (h₁ : a + 118 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_119 (a b c d : Nat) (h₁ : a + 119 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_120 (a b c d : Nat) (h₁ : a + 120 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_121 (a b c d : Nat) (h₁ : a + 121 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_122 (a b c d : Nat) (h₁ : a + 122 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_123 (a b c d : Nat) (h₁ : a + 123 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_124 (a b c d : Nat) (h₁ : a + 124 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_125 (a b c d : Nat) (h₁ : a + 125 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_126 (a b c d : Nat) (h₁ : a + 126 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_127 (a b c d : Nat) (h₁ : a + 127 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_128 (a b c d : Nat) (h₁ : a + 128 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_129 (a b c d : Nat) (h₁ : a + 129 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_130 (a b c d : Nat) (h₁ : a + 130 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_131 (a b c d : Nat) (h₁ : a + 131 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_132 (a b c d : Nat) (h₁ : a + 132 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_133 (a b c d : Nat) (h₁ : a + 133 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_134 (a b c d : Nat) (h₁ : a + 134 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_135 (a b c d : Nat) (h₁ : a + 135 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_136 (a b c d : Nat) (h₁ : a + 136 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_137 (a b c d : Nat) (h₁ : a + 137 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_138 (a b c d : Nat) (h₁ : a + 138 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_139 (a b c d : Nat) (h₁ : a + 139 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_140 (a b c d : Nat) (h₁ : a + 140 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_141 (a b c d : Nat) (h₁ : a + 141 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_142 (a b c d : Nat) (h₁ : a + 142 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_143 (a b c d : Nat) (h₁ : a + 143 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_144 (a b c d : Nat) (h₁ : a + 144 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_145 (a b c d : Nat) (h₁ : a + 145 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_146 (a b c d : Nat) (h₁ : a + 146 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_147 (a b c d : Nat) (h₁ : a + 147 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_148 (a b c d : Nat) (h₁ : a + 148 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_149 (a b c d : Nat) (h₁ : a + 149 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_150 (a b c d : Nat) (h₁ : a + 150 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_151 (a b c d : Nat) (h₁ : a + 151 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_152 (a b c d : Nat) (h₁ : a + 152 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_153 (a b c d : Nat) (h₁ : a + 153 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_154 (a b c d : Nat) (h₁ : a + 154 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_155 (a b c d : Nat) (h₁ : a + 155 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_156 (a b c d : Nat) (h₁ : a + 156 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_157 (a b c d : Nat) (h₁ : a + 157 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_158 (a b c d : Nat) (h₁ : a + 158 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_159 (a b c d : Nat) (h₁ : a + 159 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_160 (a b c d : Nat) (h₁ : a + 160 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_161 (a b c d : Nat) (h₁ : a + 161 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_162 (a b c d : Nat) (h₁ : a + 162 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_163 (a b c d : Nat) (h₁ : a + 163 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_164 (a b c d : Nat) (h₁ : a + 164 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_165 (a b c d : Nat) (h₁ : a + 165 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_166 (a b c d : Nat) (h₁ : a + 166 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_167 (a b c d : Nat) (h₁ : a + 167 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_168 (a b c d : Nat) (h₁ : a + 168 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_169 (a b c d : Nat) (h₁ : a + 169 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_170 (a b c d : Nat) (h₁ : a + 170 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_171 (a b c d : Nat) (h₁ : a + 171 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_172 (a b c d : Nat) (h₁ : a + 172 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_173 (a b c d : Nat) (h₁ : a + 173 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_174 (a b c d : Nat) (h₁ : a + 174 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_175 (a b c d : Nat) (h₁ : a + 175 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_176 (a b c d : Nat) (h₁ : a + 176 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_177 (a b c d : Nat) (h₁ : a + 177 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_178 (a b c d : Nat) (h₁ : a + 178 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_179 (a b c d : Nat) (h₁ : a + 179 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_180 (a b c d : Nat) (h₁ : a + 180 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_181 (a b c d : Nat) (h₁ : a + 181 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_182 (a b c d : Nat) (h₁ : a + 182 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_183 (a b c d : Nat) (h₁ : a + 183 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_184 (a b c d : Nat) (h₁ : a + 184 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_185 (a b c d : Nat) (h₁ : a + 185 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_186 (a b c d : Nat) (h₁ : a + 186 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_187 (a b c d : Nat) (h₁ : a + 187 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_188 (a b c d : Nat) (h₁ : a + 188 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_189 (a b c d : Nat) (h₁ : a + 189 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_190 (a b c d : Nat) (h₁ : a + 190 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_191 (a b c d : Nat) (h₁ : a + 191 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_192 (a b c d : Nat) (h₁ : a + 192 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_193 (a b c d : Nat) (h₁ : a + 193 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_194 (a b c d : Nat) (h₁ : a + 194 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_195 (a b c d : Nat) (h₁ : a + 195 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_196 (a b c d : Nat) (h₁ : a + 196 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_197 (a b c d : Nat) (h₁ : a + 197 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_198 (a b c d : Nat) (h₁ : a + 198 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_199 (a b c d : Nat) (h₁ : a + 199 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_200 (a b c d : Nat) (h₁ : a + 200 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_201 (a b c d : Nat) (h₁ : a + 201 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_202 (a b c d : Nat) (h₁ : a + 202 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_203 (a b c d : Nat) (h₁ : a + 203 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_204 (a b c d : Nat) (h₁ : a + 204 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_205 (a b c d : Nat) (h₁ : a + 205 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_206 (a b c d : Nat) (h₁ : a + 206 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_207 (a b c d : Nat) (h₁ : a + 207 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_208 (a b c d : Nat) (h₁ : a + 208 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_209 (a b c d : Nat) (h₁ : a + 209 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_210 (a b c d : Nat) (h₁ : a + 210 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_211 (a b c d : Nat) (h₁ : a + 211 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_212 (a b c d : Nat) (h₁ : a + 212 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_213 (a b c d : Nat) (h₁ : a + 213 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_214 (a b c d : Nat) (h₁ : a + 214 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_215 (a b c d : Nat) (h₁ : a + 215 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_216 (a b c d : Nat) (h₁ : a + 216 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_217 (a b c d : Nat) (h₁ : a + 217 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_218 (a b c d : Nat) (h₁ : a + 218 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_219 (a b c d : Nat) (h₁ : a + 219 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_220 (a b c d : Nat) (h₁ : a + 220 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_221 (a b c d : Nat) (h₁ : a + 221 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_222 (a b c d : Nat) (h₁ : a + 222 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_223 (a b c d : Nat) (h₁ : a + 223 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_224 (a b c d : Nat) (h₁ : a + 224 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_225 (a b c d : Nat) (h₁ : a + 225 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_226 (a b c d : Nat) (h₁ : a + 226 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_227 (a b c d : Nat) (h₁ : a + 227 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_228 (a b c d : Nat) (h₁ : a + 228 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_229 (a b c d : Nat) (h₁ : a + 229 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_230 (a b c d : Nat) (h₁ : a + 230 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_231 (a b c d : Nat) (h₁ : a + 231 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_232 (a b c d : Nat) (h₁ : a + 232 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_233 (a b c d : Nat) (h₁ : a + 233 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_234 (a b c d : Nat) (h₁ : a + 234 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_235 (a b c d : Nat) (h₁ : a + 235 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_236 (a b c d : Nat) (h₁ : a + 236 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_237 (a b c d : Nat) (h₁ : a + 237 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_238 (a b c d : Nat) (h₁ : a + 238 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_239 (a b c d : Nat) (h₁ : a + 239 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_240 (a b c d : Nat) (h₁ : a + 240 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_241 (a b c d : Nat) (h₁ : a + 241 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_242 (a b c d : Nat) (h₁ : a + 242 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_243 (a b c d : Nat) (h₁ : a + 243 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
theorem slow_244 (a b c d : Nat) (h₁ : a + 244 < b) (h₂ : b < c + 6) (h₃ : c ≤ d) :
    a + 1 < d + 6 + 1 := by omega
theorem slow_245 (a b c d : Nat) (h₁ : a + 245 < b) (h₂ : b < c + 0) (h₃ : c ≤ d) :
    a + 1 < d + 0 + 1 := by omega
theorem slow_246 (a b c d : Nat) (h₁ : a + 246 < b) (h₂ : b < c + 1) (h₃ : c ≤ d) :
    a + 1 < d + 1 + 1 := by omega
theorem slow_247 (a b c d : Nat) (h₁ : a + 247 < b) (h₂ : b < c + 2) (h₃ : c ≤ d) :
    a + 1 < d + 2 + 1 := by omega
theorem slow_248 (a b c d : Nat) (h₁ : a + 248 < b) (h₂ : b < c + 3) (h₃ : c ≤ d) :
    a + 1 < d + 3 + 1 := by omega
theorem slow_249 (a b c d : Nat) (h₁ : a + 249 < b) (h₂ : b < c + 4) (h₃ : c ≤ d) :
    a + 1 < d + 4 + 1 := by omega
theorem slow_250 (a b c d : Nat) (h₁ : a + 250 < b) (h₂ : b < c + 5) (h₃ : c ≤ d) :
    a + 1 < d + 5 + 1 := by omega
