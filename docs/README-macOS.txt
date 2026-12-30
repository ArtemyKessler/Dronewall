DRONEWALL 0.3.2 (прототип) для macOS 11 и новее, Apple Silicon и Intel

Dronewall.vst3       для FL Studio, Ableton Live, Reaper, Cubase и других
Dronewall.component  Audio Unit для Logic Pro и GarageBand
Dronewall.app        отдельная программа, работает без DAW

УСТАНОВКА
1. В Finder нажмите Cmd+Shift+G, вставьте ~/Library/Audio/Plug-Ins
   и скопируйте туда:
     Dronewall.vst3       в папку VST3
     Dronewall.component  в папку Components
   Если папки нет, создайте её.
2. Плагин не заверен в Apple, поэтому macOS его заблокирует.
   Если вы доверяете тому, кто его прислал, откройте Терминал и выполните:

   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Dronewall.vst3
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Dronewall.component

   Эти команды снимают блокировку только с этих двух файлов.
3. Перезапустите DAW и обновите список плагинов.

Сначала убавьте громкость: фидбэк нарастает сам. Отдельную программу
запускайте в наушниках, иначе микрофон заведётся с колонками.

Усилители и кабинеты: клик по слоту AMP или CAB, дальше нужен бесплатный
аккаунт TONE3000. Без него работает встроенный простой драйв.
Скачанное и журнал ошибок: ~/Library/Application Support/Dronewall

Исходный код: https://github.com/ArtemyKessler/Dronewall (GPLv3)
