#!/bin/sh
# Stands in for the trainer, which takes minutes and a graphics processor: takes the same arguments, prints
# what it does, and writes what it was given as the model. A target named by STAND_IN does something else.
input="$1"; target="$2"; model="$3"
case "$STAND_IN" in
    fails)  echo "some framework's chatter" >&2; echo "error: it diverged" >&2; exit 1 ;;
    dies)   kill -9 $$ ;;
    hangs)  echo "1 1.0 0.5 0.4"; echo $$ > "$STAND_IN_PID"; cat > /dev/null; echo "stopped" >> "$STAND_IN_PID"; exit 2 ;;
esac
[ -s "$input" ] || exit 1
echo "1 3.0 0.50000 0.40000"
echo "2 5.0 0.05000 0.00100"
echo "100 201.0 0.06000 0.01000"
cp "$target" "$STAND_IN_TARGET"
echo "$@" > "$model"
