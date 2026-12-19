# 2026-12-18: a slide round the reel's letters keeps the pointer (round 37)

The maintainer, 2026-12-18: sliding round the A to Z reel's inner ring must not interfere with anything else until the release.

- Home's `pieInput`, between the input layer and the controls, passes the controls' new `ownsPointer` on. The input layer then holds back other buttons, a second finger, a still touch's hold and the Menu key during the slide.
- A letter typed during a slide starts no search: the controls' `typeLetter()` says it took it.
- With controls or an input layer from before it, nothing changes.
- Test: `e2e.home-search` slides from A to E on the Games reel with a right-click, a typed letter, Shift+F10 and a wheel notch on the way (skipped with controls from before `ownsPointer`). Test hook: the D-Bus method `ReelLetter(letter)`, where a letter lies on the open reel.

Needs tick-tock-controls `feat/reel-slide-at-once` and tick-tock-input `feat/controller-owns-pointer` to have an effect; the order of merging does not matter.
