#!/bin/sh
set -eu
p=tests/active
k=firmware/Middlewares/FreeRTOS
q=firmware/Middlewares/QPC
mkdir -p tests/build/posix
cc ${VG_TEST_FLAGS:-} -std=c11 -O1 -g -ffunction-sections -fdata-sections -Wl,--gc-sections,--wrap=vApplicationTickHook,--wrap=bus_begin,--wrap=flash_launch,--wrap=flash_check,--wrap=controller_acceleration,--wrap=controller_pir -pthread -D_GNU_SOURCE -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DVG_QP -DVG_BUILD_ID='"vg5-host"' -Dprintf=vg_printf \
  -I$p -I$p/Posix -I$p/Posix/utils -I$k/include -Ifirmware/Vend -I$q/include -I$q/ports/freertos \
  -Ifirmware/Logic -Ifirmware/Board -Ifirmware/Sensors $p/harness.c \
  firmware/Vend/start.c firmware/Vend/sensor.c firmware/Vend/rules.c firmware/Vend/console.c firmware/Vend/store.c \
  firmware/Logic/*.c firmware/Board/format.c firmware/Sensors/mpu6050.c \
  $q/src/qf/qep_hsm.c $q/src/qf/qf_act.c $q/src/qf/qf_qact.c $q/src/qf/qf_dyn.c $q/src/qf/qf_mem.c $q/src/qf/qf_time.c \
  $q/ports/freertos/qf_port.c $k/tasks.c $k/queue.c $k/list.c $p/Posix/port.c $p/Posix/utils/wait_for_event.c -o tests/build/posix/active
if [ "${1:-run}" != build ]; then timeout 50 tests/build/posix/active; fi
