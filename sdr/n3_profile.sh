#!/system/bin/sh
# Offline N3-03D/E. Run in a fresh private staging directory on stock Android.
# No lifecycle changes. Abort on receiver activity or existing output.
set -eu
test "$(getprop ro.product.device)" = e3t_zv300
test "$(getprop ro.build.version.incremental)" = 29024
test "$(wc -c <in.s8)" -eq 15375360
for exe in replay pinned pscalar pneon pworker; do test -x "./$exe"; done
for file in events bench.log verify.log replay-1.csv pinned-2.csv replay-3.csv; do
    test ! -e "$file" || { echo "Existing output: $file" >&2; exit 1; }
done
set -C
check_idle() {
    test ! -f /data/raven/run/raven-analog/analog.status
    test "$(getprop init.svc.dji_glasses)" = running
    test "$(getprop init.svc.dji_sdrs_agent)" = running
    echo "stock active $(date +%s) $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq)" >>events
}
check_idle
for i in 1 2 3; do
    echo "round $i" >>events
    case $i in
        1) order="pscalar pneon pworker";;
        2) order="pneon pworker pscalar";;
        3) order="pworker pscalar pneon";;
    esac
    for exe in $order; do
        for mode in --bench-ap8 --bench-ap8-luma; do
            printf '%s %s %s ' "$i" "$exe" "$mode" >>bench.log
            "./$exe" "$mode" <in.s8 >>bench.log
        done
    done
    check_idle
    exe=replay
    if [ "$i" = 2 ]; then exe=pinned; fi
    "./$exe" --pace-ap8 <in.s8 >"$exe-$i.csv"
    check_idle
done
for exe in pscalar pneon pworker replay pinned; do
    printf '%s ' "$exe" >>verify.log
    "./$exe" --verify-ap8 <in.s8 >>verify.log
done
check_idle
echo complete >>events
