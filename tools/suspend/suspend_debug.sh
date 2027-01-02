#!/bin/bash
set -euo pipefail

power=/sys/power
state=/var/lib/suspend-debug

usage() {
    cat <<'EOF'
Find out where suspend hangs on a Linux machine.

usage: suspend_debug.sh run [--trace] freezer|devices|platform|suspend
       suspend_debug.sh report

run     one attempt, asks first, needs root; writes to /sys/power/state itself,
        so AllowSuspend=no and the services of systemd-suspend.service do not apply
report  result of the last attempt, also after a hang and a reboot

Start with freezer, go on only when a level wakes up again:

freezer   stops all processes; hang: a process or a filesystem
devices   also suspends the devices; hang: a driver
platform  also the late device steps and the firmware; hang: a PCIe port,
          a late driver step or the firmware
suspend   the real thing, wake it with a key, the lid or the power button

The first three return on their own after 5 seconds. They cannot when the
kernel itself is stuck: hold the power button. The kernel log then often
ends at "Filesystems sync", only the level and --trace tell where it was.

--trace   the kernel keeps its last step as a fake date in the hardware clock,
          which survives a forced power off. After a hang start the machine
          again within 3 minutes, then run report. "hash matches" names the
          source line and the device, sometimes several or none. Devices
          suspend one by one, so repeat a pass without --trace. The clock is
          wrong after a hang until the time is synchronized.

Needs a kernel with CONFIG_PM_DEBUG, for --trace also CONFIG_PM_TRACE_RTC.
EOF
}

fail() {
    echo "suspend_debug: $*" >&2
    exit 1
}

describe() {
    echo "level    $level"
    echo "trace    $trace"
    echo "boot     $(tr -d - < /proc/sys/kernel/random/boot_id)"
    echo "started  $(date '+%F %T')"
    echo "kernel   $(uname -r)"
    echo "machine  $(cat /sys/class/dmi/id/product_name 2>/dev/null || echo unknown)"
    echo "bios     $(cat /sys/class/dmi/id/bios_version /sys/class/dmi/id/bios_date 2>/dev/null | paste -sd ' ')"
    echo "mode     $(cat $power/mem_sleep)"
    if [[ -r /proc/driver/nvidia/params ]]; then
        echo "nvidia   $(cat /sys/module/nvidia/version 2>/dev/null) $(grep S0ixPowerManagement: /proc/driver/nvidia/params || true)"
    fi
}

restore() {
    echo none > $power/pm_test
    echo 0 > $power/pm_debug_messages
    if [[ $trace = yes ]]; then
        echo 0 > $power/pm_trace
        hwclock --systohc || true
    fi
}

attempt() {
    trap restore EXIT
    if [[ $trace = yes ]]; then
        echo 1 > $power/pm_trace
    fi

    echo 1 > $power/pm_debug_messages
    if [[ $level != suspend ]]; then
        echo "$level" > $power/pm_test
    fi

    sync
    local result=returned
    echo mem > $power/state || result=failed
    echo "result   $result" >> $state/last
    if [[ $level = suspend && -r $power/suspend_stats/last_hw_sleep ]]; then
        echo "hw sleep $(cat $power/suspend_stats/last_hw_sleep) us" >> $state/last
    fi

    sync
}

run() {
    [[ $EUID = 0 ]] || fail "run needs root"
    [[ -t 0 ]] || fail "run needs a terminal"
    [[ -w $power/pm_test ]] || fail "kernel without CONFIG_PM_DEBUG"
    [[ $trace = no || -w $power/pm_trace ]] || fail "kernel without CONFIG_PM_TRACE_RTC"

    describe
    local answer
    read -r -p "Save your work, a hang needs a forced power off. Continue? [y/N] " answer
    [[ $answer = y || $answer = yes ]] || fail "cancelled"

    install -d $state
    describe > $state/last
    sync

    local unit
    local options=()
    for unit in $(systemctl show -p Wants --value sleep.target); do
        options+=(-p "Wants=$unit" -p "After=$unit")
    done

    systemd-run --quiet --collect --wait --unit=suspend-debug "${options[@]}" /bin/bash "$(realpath "$0")" attempt "$trace" "$level"
    report
}

report() {
    [[ -r $state/last ]] || fail "no attempt recorded"
    cat $state/last

    local boot
    boot=$(awk '$1 == "boot" { print $2 }' $state/last)
    echo
    local known=no
    if journalctl -q -k -b "$boot" -n 1 >/dev/null 2>&1; then
        known=yes
        echo "kernel log of the attempt:"
        journalctl -k -b "$boot" -o short-monotonic --no-hostname --no-pager |
            awk '/PM: suspend entry/ { text = ""; open = 1 } open { text = text $0 "\n" } /PM: suspend exit/ { open = 0 } END { printf "%s", text }'
    else
        echo "The kernel log of the attempt is not in the journal."
    fi

    if grep -q '^result' $state/last; then
        return
    fi

    echo
    if [[ $boot = "$(tr -d - < /proc/sys/kernel/random/boot_id)" ]]; then
        echo "The attempt has not returned yet."
        return
    fi

    echo "The machine never came back from this attempt."
    if grep -q '^trace *yes' $state/last; then
        local next=0
        if [[ $known = yes ]]; then
            next=$boot+1
        else
            echo "reading the current boot, only valid if it is the first one after the hang"
        fi

        echo "last step before the hang, only valid if the machine started within 3 minutes:"
        journalctl -k -b "$next" -o cat --no-pager | grep -E 'Magic number|hash matches' || echo "nothing recorded"
    fi
}

command=${1-}
[[ $# = 0 ]] || shift
trace=no
case $command in
    run)
        if [[ ${1-} = --trace ]]; then
            trace=yes
            shift
        fi

        level=${1-}
        [[ $# = 1 && $level =~ ^(freezer|devices|platform|suspend)$ ]] || { usage >&2; exit 2; }
        run
        ;;

    attempt)
        [[ $# = 2 && ${INVOCATION_ID-} ]] || { usage >&2; exit 2; }
        trace=$1
        level=$2
        attempt
        ;;

    report)
        [[ $# = 0 ]] || { usage >&2; exit 2; }
        report
        ;;

    -h | --help)
        usage
        ;;

    *)
        usage >&2
        exit 2
        ;;
esac
