# Child rings for a finger on a PC handheld (2026-12-31, branch `feat/handheld-rings`)

The device matrix gives a handheld's touch screen child rings. Home's own pies already take the mode of the input that summoned them. The ones that open at an anchor (`SummonAnchored`, the clipboard) do not know the input and open as node chains.

**No code changed here.** tick-tock-input now tells every new pie the mode of the first input on it, before its first submenu opens, so a finger gets rings in those too. What is new is the test.

**Tests:** `e2e.rows-handheld` opens the anchored fan as a handheld and checks that a finger's submenu is a ring; `e2e.rows-desktop` is the same as a desktop, with a node chain. The first is skipped (77) with a tick-tock-input from before it had the handheld's rows on by default.

**Open points**

- `SummonAnchored` could carry the input; nothing needs it now.
- Not tried on a real handheld.
