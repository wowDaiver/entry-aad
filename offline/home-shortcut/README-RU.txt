ANDROID AUTO 0.12 — СВОЙ ЯРЛЫК ГЛАВНОГО МЕНЮ, v5
Все команды вводятся в Terminal НА MAC. Интернет не нужен.

ПАПКА НА ЭТОМ НОУТБУКЕ
/Users/a.perkhunov/bmw/entrynav2-wireless-aa/development/entry-aad-home-shortcut/artifacts/entry-aad-shortcuts-0.12-offline-v5

cd /Users/a.perkhunov/bmw/entrynav2-wireless-aa/development/entry-aad-home-shortcut/artifacts/entry-aad-shortcuts-0.12-offline-v5

КРАТКИЙ ПОРЯДОК
00-local-check → остановить AA в меню → 01-check → 02-install → дождаться
PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED и exit=0 →
штатный аппаратный перезапуск ГУ → подключить AA → 08-nav-enable →
открыть главный экран с плитками → 03-diagnose → 04-enable → проверить ярлык →
10-status → 07-collect. При любом STOP не продолжать следующий шаг.
Все скрипты запускаются как sh ./ИМЯ.sh, не внутри SSH-консоли.

В v4 HMI обнаружил несовпадение диспетчера до изменения меню. v5 ищет функции
через дескриптор загруженной libhmicom: RTLD_DEFAULT может возвращать PLT HMI.
Проверка Build ID и точных адресов библиотеки сохранена. Очередь берётся из
проверенного CHmiGenMessenger адаптера, vtable AppProcUnit проверяется.

ЧЕМ v5 ОТЛИЧАЕТСЯ
В v3 NAV проверен на машине, но отсутствующий CarPlay focus 0x2535 не дал ярлык.
v5 создаёт СОБСТВЕННЫЙ CHmiMainMenuEntry с focus 0x7ff1 в провайдере главного
меню state 1. Штатные пункты и кодировки не изменяются. Положение/отображение
собственного пункта ещё нужно проверить на ГУ.

Нативные операции выполняются через штатный CHmiCoroutineExecuteEvent на HMI
proc unit. Приложение AA работает в bmw::Looper; прямой доступ к меню из него
не используется. libhmicom сверяется по SHA и runtime Build ID. Библиотека BMW
в комплект НЕ включена: только наши .so, прежний наш v3 и исходный наш 0.12.
NAV-reader побайтно совпадает с проверенным на ГУ v3.
Принимаются исходный сервис 0.12 и проверенная сборка исправления стрелок
single-maneuver (SHA 664168fb…); сервис не заменяется даже при откате плагина.

Пункт добавляется только при подключённом AA и разрешённых условиях показа.
Выбор вызывает общий путь Open Android Auto. Отключение телефона, Stop, звонок,
задний ход или снятие home-shortcut убирают только наш пункт. До появления
нового AA-подключения сервис с этого пункта не запускается.

УСТАНОВКА
sh ./00-local-check.sh
  Ожидается LOCAL_READY. Нужны установленные python3, ssh, scp. Данные передаются
  по ENET папкой kit, каждый файл сверяется по SHA-256; ничего не скачивается.
  Адрес ГУ по умолчанию 169.254.1.0; другой адрес — последним аргументом скрипта.

В меню AA нажать Stop, подождать 10 секунд. Машина стоит, питание ГУ сохраняется.
sh ./01-check.sh
  Ожидаются PROFILE=upstream-0.12, CANDIDATE=0.12 и CHECK_READY_FOR_INSTALL.
  Принимаются только известная официальная 0.12, проверенный v3 и кандидат v5.
sh ./02-install.sh
  Дождаться MAC_BACKUP_VERIFIED, итогового read-only подтверждения и exit=0.
  Сохраняются исходный 0.12 и уже имеющаяся копия на ГУ в
  /var/local/data/AA/home-shortcut-backup-v3; Mac-копия — reports/ДАТА-install.
  Записываются только наш libEntryAad.so и наш nav-shortcut. entry-aad,
  aa-supervisor, ресурсы, USB-настройки, автозапуск, приборка и BMW-файлы не обновляются.
  Скрытые .home-shortcut-v3-* inode-ссылки нужны для remount-ro; не удалять их во время теста.

Только после успеха штатно перезапустить ГУ кнопкой питания. Скрипты не делают
reboot. SSH reboot в прошлой проверке оставил чёрный экран; аппаратный перезапуск
восстановил меню и SSH. Причина не установлена, программный reboot не рекомендуем.
Stop/Start AA не выгружает библиотеку HMI и не заменяет этот перезапуск.

ДИАГНОСТИКА И ВКЛЮЧЕНИЕ
Подключить AA обычным способом, дождаться изображения, нажать MENU.
sh ./08-nav-enable.sh
  READY: reader registered и NAV_ENABLED_TEST_MENU_THEN_NAV_WITH_CONNECTED_AA.
  Проверить MENU → NAV, затем снова MENU и открыть главный экран с плитками.
sh ./03-diagnose.sh
  Проверяет загруженный inode нового .so, нативный dispatcher/connector,
  state-1 провайдер, Media focus 0x1c8a/target 20 и свободный focus 0x7ff1.
  Ожидаются [HomeOwned] probe ready: state-1 provider and Media verified ...
  и PROBE_READY_BUTTON_NOT_ENABLED. На этом шаге пункт ещё не создаётся.
  При отказе не обходить проверки: собрать 07-collect и использовать откат.
sh ./04-enable.sh
  Ещё один probe, затем active: owned Android Auto main-menu entry 0x7ff1 published
  и HOME_SHORTCUT_ENABLED. Это подтверждает публикацию, а не проверку картинки.
  Найти Android Auto на главном экране, выбрать контроллером и нажать.
  Отдельно проверить касание подписи/пункта, если экран сенсорный.
  Проверить MENU → ярлык несколько раз, Stop/отключение AA → пункт исчезает,
  новое подключение → пункт возвращается. Если пункта нет или поведение другое,
  сохранить фото и журналы; не повторять установку вслепую.

СТАТУС И ВЫКЛЮЧЕНИЕ
sh ./10-status.sh
sh ./07-collect.sh
  Всё сохраняется в reports рядом со скриптами, без отправки в интернет.
  До перезапуска собрать app.log, nav-reader.log, service-tail.log, статус и SHA.
sh ./09-nav-disable.sh
  Выключить только NAV.
sh ./05-disable.sh
  Выключить оба режима и probe. Наш пункт должен удалиться; NAV-reader остановится.

ОТКАТ
Остановить AA в его меню и подождать 10 секунд.
sh ./12-restore-nav.sh
  Вернуть проверенный v3 с NAV и тем же NAV-reader; home/probe выключены,
  nav-shortcut снова включён. Дождаться read-only подтверждения и exit=0,
  затем штатный аппаратный перезапуск ГУ. Этот шаг не возвращает код BMW.
sh ./06-restore.sh
  Полный возврат исходного libEntryAad.so 0.12, удаление своего NAV-reader,
  возврат прежних maintenance/app-guard/app.disable. После exit=0 и read-only
  подтверждения — аппаратный перезапуск. Два основных AA-процесса не заменялись.

Если SSH оборвался ВО ВРЕМЯ ЗАПИСИ:
sh ./11-resume.sh
  Только читает результат последнего install/restore/restore-nav, не начинает запись.
  Не запускать второй установщик и не перезапускать ГУ, пока writer может работать.
  При Writer failed искать AUTOMATIC_ROLLBACK_VERIFIED и read-only статус;
  при MANUAL_RECOVERY_REQUIRED сохранить отчёты и не включать режимы.

При FIRMWARE_MISMATCH, UNKNOWN_INSTALLED_VERSION, UNKNOWN_NAV_HELPER,
LOADER_FAILED, повреждённой копии или lock не обходить проверки.
При AA_RUNNING остановить AA в его меню. При AA_NOT_CONNECTED подключить телефон.
При PROBE_NOT_READY или ENABLE_FAILED_FLAG_REMOVED — сохранить 07-collect,
выключить 05-disable, при необходимости 12-restore-nav. При ROOT_NOT_READ_ONLY
сначала проверить результат writer и собрать логи; не делать reboot посреди записи.
При зависании экрана попытаться 05-disable/откат по SSH. Если SSH недоступен —
штатный аппаратный перезапуск; защиту app.disable/app-guard вслепую не удалять.
