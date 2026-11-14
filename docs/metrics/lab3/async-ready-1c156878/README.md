# Нова збірка до MCU-регресії

vg3-1c156878f9b8f9ca, ELF13d544c7913b. Це лише ARM build і headless перевірки. UART TX IRQ використовує512 байтів,511 корисних,без TC wait. Export видає один рядок за console release; journal має окремий snapshot64. Черга EVENT8 має пріоритет над export. При браку room продюсери повертаються до циклу, telemetry skips і notice drops рахуються. Stats видається по рядку, а його cadence accumulation заморожене. Короткі звичайні команди можуть виконуватися між рядками export; другий великий запит повертає BUSY.

26 host-груп:15 початкових,6 audit/cadence,4 runtime,1 actual-console-TX з host register adapter. Clang/GCC та ASan/UBSan пройдені. Red log відтворює перевищення скінченного TX budget у старому exporter. Host не встановлює реальний WCET або timing.

Flash28552/28672,вільно120 байтів; static RAM5544,linker RAM8104/12288. Runtime stack/heap нової версії ще не виміряні. Попередні eed2 min/avg/max,968/972stack і1032heap цій версії не приписуються. Повні source/artifact/log SHA в manifest.json. Фізична flash/ECC/power-cut лишається непідтвердженою.
