#!/bin/bash
cd "$(dirname "$0")" || exit 1
MODULES="fnd ledbar dotmatrix rotary buzzer"

unload() {
    for m in $MODULES; do
        if grep -q "^$m " /proc/modules; then
            sudo rmmod $m && echo "내림: $m" || echo "내리기 실패: $m"
        fi
    done
}

load() {
    for m in $MODULES; do
        sudo insmod $m.ko && echo "올림: $m" || echo "올리기 실패: $m"
    done
    sleep 1
    for m in $MODULES; do
        [ -e /dev/$m ] && echo "OK   /dev/$m" || echo "없음 /dev/$m"
    done
}

case "$1" in
    on)  unload; load ;;
    off) unload ;;
    *)   echo "사용법: ./modules.sh on | off" ;;
esac
