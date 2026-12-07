#!/bin/sh
# In the lab container: shell main (fresh clone) with this checkout as home-search; run home-search tests.
set -u
rm -rf /tmp/shell && git clone -q --depth 1 https://github.com/Stealthx3/tick-tock-shell /tmp/shell || exit 1
b=/src/tick-tock-home-search/build-lab/shell
cmake -S /tmp/shell -B $b -G Ninja -DBUILD_TESTING=ON -DFETCHCONTENT_SOURCE_DIR_TICKTOCKHOMESEARCH=/src/tick-tock-home-search >$b.c.log 2>&1 || { tail -30 $b.c.log; exit 1; }
cmake --build $b >$b.b.log 2>&1 || { grep -E -A6 "error|FAILED" $b.b.log | head -40; }
export TICKTOCK_TEST_KEEP=/src/tick-tock-home-search/build-lab/keep
QT_QPA_PLATFORM=offscreen dbus-run-session -- ctest --test-dir $b -R home-search --output-on-failure >$b.t.log 2>&1
grep -E "FAIL|tests passed|Test +#" $b.t.log | tail -30
