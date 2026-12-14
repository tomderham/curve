#!/bin/sh
# Runs every automated test suite (each tests/*/run.sh) and says which failed. The other folders
# in tests/ are tools run by hand: the AU stability and AU parallel tests, the loopback capture
# checks and the AirPods idle probes.
#
# Usage: sh tests/run_all.sh
here="$(cd "$(dirname "$0")" && pwd)"
failed=""
count=0

# JUCE's modules first, once, for the suites that need them
sh "$here/common/juce_modules.sh" > /dev/null || exit 1

for script in "$here"/*/run.sh; do
    suite="$(basename "$(dirname "$script")")"
    count=$((count + 1))
    log="$(mktemp)"

    if sh "$script" > "$log" 2>&1; then
        echo "passed  $suite: $(tail -1 "$log")"
    else
        echo "FAILED  $suite"
        sed 's/^/    /' "$log" | grep -v "^ *ok  " | tail -40
        failed="$failed $suite"
    fi

    rm -f "$log"
done

if [ -n "$failed" ]; then
    echo
    echo "Failed:$failed"
    exit 1
fi

echo
echo "All $count suites passed"
