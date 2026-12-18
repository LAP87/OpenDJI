#!/system/bin/sh
# Run from the bundle root. No transport, service changes or RF operations.
set -eu
umask 077
case "${1:-}" in
    offline) dest=offline ;;
    paced) dest=paced ;;
    *) echo "choose offline or paced" >&2; exit 2 ;;
esac
sha256sum -c SHA256SUMS
mkdir "$dest"
set -C
for signal in clean noisy; do
    test "$(wc -c < "$signal.s8")" -eq 15375360
    for exe in scalar neon q24 q28 q34 q38; do
        if [ "$dest" = offline ]; then
            timeout 90 qemu-aarch64 "./$exe" --verify-ap8
        else
            "./$exe" --verify-ap8
        fi < "$signal.s8" > "$dest/$signal-$exe.txt"
        # Exclude variable processing and render times from the comparison.
        sed 's/ render_us=[0-9]* processing_us=[0-9]* / /' "$dest/$signal-$exe.txt" > "$dest/$signal-$exe.sig"
        grep -q 'fields=59 published=59 last_id=59 color_locked=1 vsync=60 colors=59 id_errors=0 hash=' "$dest/$signal-$exe.sig"
        cmp "$dest/$signal-scalar.sig" "$dest/$signal-$exe.sig"
    done
done
if [ "$dest" = offline ]; then echo "12 offline checks passed"; exit 0; fi

# Rotate the starting build to limit order bias. Each run buffers timestamps
# in anonymous RAM and writes the trace locally after the last publication.
for round in 1 2 3; do
    case $round in
        1) order="scalar neon q24 q28 q34 q38" ;;
        2) order="q24 q28 q34 q38 scalar neon" ;;
        3) order="q34 q38 scalar neon q24 q28" ;;
    esac
    for exe in $order; do
        for signal in clean noisy; do
            echo "$round $exe $signal" >> "$dest/order.log"
            "./$exe" --pace-ap8 < "$signal.s8" > "$dest/$signal-$exe-$round.csv"
        done
    done
done
