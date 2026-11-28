# VendGuard

Захист корпусу торгового автомата від ударів та реєстрація світлової ознаки відкриття сервісного відсіку. Поява покупця є інформаційною подією. Світлова ознака в охороні дає тривогу, в обслуговуванні — сервісну подію. Удар реєструється в обох режимах.

Шостак Богдан, ІО-36. ЛР5 реалізує VendGuard на QP/C поверх FreeRTOS. [Результати ЛР5](docs/lab5-report.md) та [будова прошивки](docs/qp-design.md).

## Збірка та перевірка

```sh
make build
make test
make sanitize
make coverage
```

ARM-збірка створює firmware/build-lab5/firmware.elf, firmware.hex і firmware.bin. Для однакового GCC-покриття з CI:

```sh
docker run --rm -v "$PWD:/workspace" -w /workspace vendguard-build:lab3 make coverage
python3 tools/check_coverage.py tests/coverage/Linux-aarch64
```

Каталог покриття відповідає архітектурі контейнера; на x86_64 використати Linux-x86_64. Хостові тести перевіряють переносні Sensors/Logic; власний STM32-код перевіряється ARM-збіркою і Wokwi.

Функціональні перевірки чотирьох AO з адаптерами периферії виконуються у FreeRTOS/POSIX:

```sh
docker run --rm -v "$PWD:/workspace" -w /workspace vendguard-build:lab3 sh tests/active/build.sh
```

## Wokwi

[Конфігурація VendGuard](wokwi.toml) завантажує HEX із `firmware/build-lab5/` і використовує ELF цієї ж збірки QP/C.

Відкрити корінь проєкту у VS Code, виконати `Wokwi: Start Simulator`. Початкові умови: LDR 1 lux, MPU Z=1g, PIR LOW. Готовність каналів перевірити за LIGHT_READY та BACKGROUND_READY. У виміряному запуску MPU залишився без калібрування. BOOT/CHECK/READY і STATUS повідомляють стан; LED змінює стан раз на секунду.

Команди з Enter: `guard`, `service`, `status`, `probe`, `journal`, `calibrate`, `mpu 69`, `mpu 68`. Для зовнішнього UART увімкнено RFC2217 localhost:48447. Скрипт tools/serial_command.py використовує pyserial 3.5:

ЛР3 додає `version`, `measure on`, `stats`, `memory`, `telemetry 0/1`, `verify`, `durable`, `store pause` і `store retry`. `stats` зупиняє вимірюване вікно до нового `measure on`. Опис метрик і повних сценаріїв міститься у [baseline-lab4.md](docs/baseline-lab4.md).

```sh
python3 -m venv /tmp/vendguard-serial
/tmp/vendguard-serial/bin/pip install pyserial==3.5
/tmp/vendguard-serial/bin/python tools/serial_command.py status --port 48447 --output /tmp/vendguard-status.txt
```

Поточний запуск записує local/demo/recording.vcd. Для порівняння зі стартом 27 листопада відкрити [запис аналізатора](docs/captures/lab5/startup.vcd). Підключення аналізатора ЛР3 наведено у [tasks.md](docs/tasks.md). Історичні записи ЛР2 мають початкові канали.

## Матеріали ЛР2

- [Звіт PDF](docs/lab_2/report.pdf).
- [Підключення та первинні джерела](docs/pinout.md).
- [Архітектура](docs/architecture.md) та [числові критерії](docs/lab2-design.md).
- [UART-протокол](docs/uart.md), [тести](docs/testing.md), [залежності](docs/dependencies.md).
- [Записи та вимірювання](docs/captures/analysis.md): VCD, sigrok .sr, налаштування .pvs, декодування і SHA-256.
- [PRD](docs/PRD.md), [контекст](CONTEXT.md), [результати лабораторних](docs/lab-plan.md).
- [Текст pull request](docs/lab_2/pull-request.md).

Сигнали записано із запущеної прошивки Wokwi. Фізичні струми, електричні фронти та реальні удари потребують окремого стенда. RAM-журнал доповнено постійним CRC-аудитом. Підтвердження flash/ECC і power-cut ще потрібне; календарного часу й автентифікації UART немає.


## Звіти

- [ЛР1: звіт](docs/reports/lab1-vendguard.pdf)
- [ЛР2: звіт](docs/lab_2/report.pdf)
- [ЛР3: фінальний звіт](docs/reports/lab3-vendguard.pdf)
- [ЛР5: звіт](docs/reports/lab5-vendguard.pdf)
- [ЛР4: фінальний звіт](docs/reports/lab4-vendguard.pdf)
