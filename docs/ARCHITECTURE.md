# Arsitektur `plasma-dynamic-island`

Dokumen ini menjelaskan cara fork `ReyyIchiro/plasma-dynamic-island` bekerja berdasarkan source
saat ini. Tujuannya agar AI agent memahami alur sebelum mengubah apa pun. Aturan wajib ada di
[`AGENTS.md`](../AGENTS.md); prosedur kerja ada di [`AI_WORKFLOW.md`](AI_WORKFLOW.md).

---

## 1. Identitas, tujuan, dan batas fork

- Aplikasi: notch/panel atas layar untuk KDE Plasma 6 Wayland.
- Upstream: `Alnyz/dynamic-island` (MIT). Fork: `ReyyIchiro/plasma-dynamic-island` (MIT).
- Identitas aplikasi **sengaja sama dengan upstream**:
  - target/binary: `dynamic-island`
  - QML module: `Island`
  - D-Bus service: `io.github.alnyz.DynamicIsland`
  - config: `~/.config/dynamic-island.conf`
  - data: `~/.local/share/dynamic-island/`
  - autostart/desktop entry: `dynamic-island.desktop`
- Tujuan fork: hardening lokal (single instance, snapshot/restore Plasma aman, permission privat,
  autostart aman, pilihan monitor dengan default layar primer Qt, alert power profile, daftar
  perangkat Wi-Fi/Bluetooth dari tombol cepat) sambil tetap mudah sinkron dengan upstream.
- Perubahan yang menyentuh identitas/API Plasma harus diisolasi dan punya fallback agar tidak
  menjatuhkan seluruh island jika Plasma berubah.

---

## 2. Stack dan dependensi

- Bahasa: C++17 + QML (Qt Quick), logika murni di `qml/logic.js` dan `qml/weather.js`.
- Framework:
  - Qt 6.8+ (mesin ini: Qt 6.12.1) — Core, Gui, Quick, QuickControls2, Network, Concurrent,
    DBus, Widgets, ShaderTools, QuickTest, Test.
  - KDE Frameworks 6 (mesin ini KF 6.33): Config, GlobalAccel, IdleTime, WindowSystem,
    CalendarCore, GuiAddons.
  - LayerShellQt (`scope=dock`, layer Top/Overlay, exclusive zone -1).
  - `libdbus-1` (koneksi monitor read-only untuk NotificationWatcher, JobWatcher,
    PowerProfileWatcher).
  - PipeWire `pw-play` untuk suara adzan; `QProcess` untuk beberapa utilitas eksternal.
- Build: CMake >= 3.24, Ninja, `RelWithDebInfo`, install prefix `~/.local` di mesin ini.
- Tidak ada database/server jaringan milik aplikasi; semua data lokal berada di file user.

---

## 3. Peta file

### 3.1 Entry point dan lifecycle (C++)

| File | Peran |
|---|---|
| `src/main.cpp` | Mode `--restore-plasma`, `InstanceGuard`, `QApplication`, nama/desktop file, signal handler, `aboutToQuit` restore, load QML `Island/Main`, setup LayerShellQt (`closeOnDismissed=false`), `show()` setelah QML memilih layar |
| `src/instanceguard.{h,cpp}` | Lock `QLockFile` di `$XDG_RUNTIME_DIR/dynamic-island.lock` (fallback temp per uid); instance kedua keluar |
| `src/appconfig.{h,cpp}` | Singleton `AppConfig`: path `~/.config/dynamic-island.conf` (dibuat `0600`), toggle autostart desktop entry dengan quoting Exec yang aman, tulis atomik |
| `src/plasmasettings.{h,cpp}` | Singleton `PlasmaSettings`: snapshot/tulis/restore OSD + popup Plasma lewat recovery state `plasma-state.json` |
| `src/inputregion.{h,cpp}` | Singleton `InputRegion`: mask input Qt Wayland, keyboard interactivity LayerShellQt, layer Top/Overlay, blur KWin rounded region |
| `src/screens.{h,cpp}` | Singleton `Screens`: daftar monitor terhubung (deteksi hotplug event-driven), `resolve()`/`describe()`, `applyToWindow()` memindahkan window + layer-shell ke monitor pilihan/default primer |
| `src/wallclock.{h,cpp}` | Singleton `WallClock`: `QTimer` event loop 15 detik untuk jam glance/panel; properti `active` menyalakan/menghentikan timer, `resync()` memaksa refresh segera setelah surface dipetakan ulang, aplikasi kembali aktif, atau panel/glance kembali tampil |

### 3.2 Tipe C++ untuk QML (semuanya terdaftar di `qt_add_qml_module`)

| File | Peran / integrasi |
|---|---|
| `src/systemstatus.{h,cpp}` | Singleton status sistem: baterai/charger, volume/mute, Wi-Fi/BT, DND, keep-awake, VPN, brightness, edit mode, screenshot, lock, disk/memory/CPU temp, color picker; memanggil `wpctl`, `nmcli`, `bluetoothctl`, `spectacle`, `loginctl`, `plasma-systemmonitor`, `filelight`, `konsole`; D-Bus system/session (UPower, NetworkManager, ScreenBrightness, PolicyAgent, Notifications) |
| `src/systemstats.{h,cpp}` | Singleton tab System: sampling `/proc`, `/sys`, suhu CPU, memori, disk, baterai, jaringan, top apps; hanya membaca saat `sample()` dipanggil tab |
| `src/notifier.{h,cpp}` | Singleton `Notifier.timerDone`: kirim notifikasi kritis `org.freedesktop.Notifications.Notify` (timer tetap berbunyi saat DND) |
| `src/soundplayer.{h,cpp}` | Singleton pemutar adzan via `pw-play`, file dicari di `dynamic-island/` pada data dir |
| `src/mpriseeks.{h,cpp}` | Singleton penolong posisi MPRIS (`Seeked`, baca posisi player) untuk melengkapi kekurangan modul MPRIS Plasma |
| `src/calendarsource.{h,cpp}` | Unduh iCal (async), parse di thread terpisah, ekspansi occurrence, link meeting, cache hash |
| `src/bluetoothwatcher.{h,cpp}` | Pantau BlueZ (`GetManagedObjects`, `PropertiesChanged`): device connect/disconnect + battery untuk alert/glance; `allDevices` untuk popup (connected/paired/discovered), adapter `present`/`powered`/`discovering`, discovery hanya saat popup aktif (timer 15 detik), `setPowered`, `connectDevice`/`disconnectDevice` lewat D-Bus `Device1`, pairing lewat `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>` dengan MAC tervalidasi; `error` yang bisa ditindaklanjuti |
| `src/wifinetworks.{h,cpp}` | `WifiNetworks`: daftar/kontrol Wi-Fi langsung lewat D-Bus sistem NetworkManager (`GetAll`, AccessPoint maks 96 path, Settings cache profil, `RequestScan` hanya aktif, `ActivateConnection`, `AddAndActivateConnection2`, `Update2`, `Disconnect`); dedup per SSID (connected dulu lalu sinyal terkuat), password hanya dikirim sebagai secret D-Bus (tidak pernah argumen proses/log), validasi WPA/WPA2/WPA3-SAE/WEP/enterprise, error mapping ramah pengguna |
| `src/camerawatcher.{h,cpp}` | Poll `/proc` untuk app yang membuka `/dev/video*` saat `enabled` |
| `src/capslockwatcher.{h,cpp}` | Poll LED `/sys/class/leds/*capslock`/`*numlock` tiap 250 ms saat `enabled`; emit pressed |
| `src/updateswatcher.{h,cpp}` | Jalankan `checkupdates` tiap 30 menit saat enabled; daftar paket; `upgrade()` buka Konsole dengan paru/yay/pacman |
| `src/jobwatcher.{h,cpp}` | Monitor D-Bus `org.kde.JobViewV3.update`/`terminate` + `NameOwnerChanged` untuk progress file copy/download; koneksi libdbus read-only |
| `src/notificationwatcher.{h,cpp}` | Monitor D-Bus `Notify` + reply id Plasma lewat libdbus; deskripsi notifikasi aman (strip HTML, batasi 3 tombol aksi); `invokeAction()` memanggil Plasma `org.kde.NotificationManager.InvokeAction`; koneksi monitor read-only |
| `src/powerprofilewatcher.{h,cpp}` | Monitor D-Bus `org.kde.osdService.powerProfileChanged` ke `org.kde.plasmashell` `/org/kde/osdService` lewat libdbus read-only; emit `profileChanged(QString)` |
| `src/fullscreenwatcher.{h,cpp}` | D-Bus service `io.github.alnyz.DynamicIsland` `/FullScreen`; muat/unload KWin script `dynamic-island-fullscreen`; terima laporan layar/fullscreen/switch dari KWin |
| `src/windowactivator.{h,cpp}` | Singleton yang menjalankan KWin script sekali pakai (nama unik per run, hapus setelah 2s) untuk mengangkat jendela app; fallback `gtk-launch` dengan validasi regex desktop entry; D-Bus `/WindowActivator` callback `noWindow` |
| `src/panelshortcut.{h,cpp}` | Registrasi global shortcut KGlobalAccel `Meta+N` dan `Meta+Shift+V` di bawah desktop file name `dynamic-island` |
| `src/blursettings.{h,cpp}` | Singleton pengaturan kekuatan blur KWin (Better Blur DX/Force Blur/Blur), dibaca dari `kwinrc` |
| `src/covercolor.{h,cpp}` | Ambil warna dominan cover lagu untuk tint kontrol musik |
| `src/clipboardhistory.{h,cpp}` | Riwayat clipboard sendiri (`history.json` + PNG), folder `0700`, file `0600`, tulis atomik, maksimum 50 unpinned + pinned, undo take/restore/discard |
| `src/notesstore.{h,cpp}` | Catatan satu file `.txt` per note di `~/.local/share/dynamic-island/notes`, folder/file privat |
| `src/todostore.{h,cpp}` | To-Do di `todo.json`, urutan tetap, undo, migrasi sekali dari QSettings legacy, file/folder privat |
| `src/notificationlog.{h,cpp}` | Simpan riwayat notifikasi JSON di `notifications.json`, privat |

### 3.3 QML (modul `Island`, resource tertanam di binary)

| File | Peran |
|---|---|
| `qml/Main.qml` | Composition root: root `Window` transparan `900×460` sebagai kanvas; membuat semua sumber/watcher (termasuk `WifiNetworks` dan `BluetoothWatcher`), `Prefs`, `SettingsWindow`; mendefinisikan `applyScreen()` (`Screens.apply` + `WallClock.resync()`) beserta `Connections` ke `prefs.display.screen`/`Screens.screensChanged`; meneruskan `screenList: Screens.screens` ke `SettingsWindow`; mendefinisikan `root.alert()`, `queueAlert()`, `urgentAlert()`, `flushAlerts()`, timer berkala, koneksi D-Bus/sistem; mem-bind `SystemStatus`/`WifiNetworks`/`BluetoothWatcher`/`WallClock` ke `Island` |
| `qml/Island.qml` | Visual utama notch/pill/panel: state `mode` (`idle`, `compact`, `peek`, `alert`, `menu`, `tour`, `open`), ukuran, animasi, event pointer/scroll/swipe, `showAlert()`, timer alert, mode `hiddenByUser`, tuck di fullscreen, indikator mic/camera/shelf, wiring sinyal ke Main; tinggi `open` mengikuti `HomePanel.fitHeight`/`quickPopupNeed`; `wallClock` yang diinjeksi hanya aktif saat glance idle terlihat atau panel `open` dan meneruskan `tick()` ke glance/`HomePanel.refreshClock()`; hover notifikasi panjang memperluas tinggi alert sampai `maxAlertHeight` (lebar tetap 400), scroll di dalam teks tidak mengubah volume, dan `openOnHover` tidak membuka panel saat alert tampil |
| `qml/HomePanel.qml` | Host tab Home/Music/Timer/dll; mem-bind `status`/`wifiNetworks`/`bluetoothWatcher` ke `QuickButtons`, menghitung `quickPopupNeed`/`fitHeight`, meneruskan `wantsKeyboard`/`typing` dari popup; jam/date panel diperbarui lewat `refreshClock()` dari `Island` |
| `qml/QuickButtons.qml` | Tombol cepat Battery/Volume/Wi-Fi/Bluetooth/DND/Awake/Screenshot/Lock; klik kiri Wi-Fi/Bluetooth membuka popup daftar, klik kanan toggle radio lewat `SystemStatus`; `status`/backend dapat diinjeksi untuk test; mengekspos `popupBottom` agar panel memberi ruang |
| `qml/WifiPopup.qml` | Popup daftar jaringan Wi-Fi: radio + scan/refresh di header, baris connected/saved/security/sinyal, connect/disconnect, form password inline (`TextInput` echoMode Password) yang meminta keyboard Island dan dibuang saat popup ditutup, error terbatas 4 baris, list maks 220 px |
| `qml/BluetoothDevices.qml` | Popup daftar perangkat Bluetooth: radio + scan di header, baris connected/paired/available dengan battery/RSSI, tombol Pair/Connect/Disconnect, indikator sibuk, hint adapter mati/tidak ada, error terbatas 4 baris, list maks 220 px |
| `qml/AlertView.qml` | Render semua jenis alert di pill tertutup: volume/brightness, microphone mute/unmute, profile, notifikasi, job, power/charger, privacy, event, quake, vpn, memory/heat, internet, disk, color, capslock/numlock, prayer, dll. Alert notifikasi memakai tile ikon, nama aplikasi + `now`, judul/isi, penanda urgensi, divider, dan tombol pill; saat hover judul/isi membungkus penuh, kartu dibatasi `maxHeight`, dan konten yang melebihi tinggi digulir (`scrollY`, `notificationScrollbar`, `WheelHandler`). Semua elemen penting memakai `objectName` untuk test |
| `qml/NotificationsTab.qml` | Riwayat notifikasi tersimpan per aplikasi: header dengan badge baru/all seen dan tombol pill Clear all, kartu aplikasi dua kolom (ikon, nama, badge jumlah), baris dengan titik baru, judul, isi, waktu, tombol hapus saat hover, serta empty state; mengirim `openRequested`/`removeRequested`/`clearRequested` |
| `qml/logic.js` | Fungsi murni: ukuran alert `alertSize()`, tata letak notifikasi hover `notificationLayout()`, state island `islandState()`, gating fullscreen `fullScreenAllowed()`, mapping profile `powerProfile()`, pilihan monitor `screenChoices()`/`screenConnected()`, parsing/format/helpers, tema `themeColors()` dll. |
| `qml/Prefs.qml` | Skema setting (`QtCore.Settings` di `~/.config/dynamic-island.conf`): defaults, kategori `style`, `shape`, `behaviour`, `display`, `calendar`, `weather`, `prayer`, `quickButtons`, `idle`, `show`, `history`, `fullScreen`, `tools`, `panel`; `reset()` |
| `qml/SettingsWindow.qml` | Jendela setting (QtQuick Controls + Kirigami), pencarian setting, binding ke `Prefs`, toggle autostart, halaman **Display** dengan ComboBox `monitorPicker` + label fallback `monitorMissing`, kustomisasi |
| Tab/komponen lain | `MusicPlayer.qml`/`MusicCard.qml`/`CoverFlyer.qml`/`Bars.qml`/`Pill.qml`/`Mixer.qml`/`VolumeSlider.qml`, `TimerModel.qml`/`TimerCard.qml`/`TimerTab.qml`, `MonthCalendar.qml`/`UpNext.qml`/`PrayerCard.qml`/`PrayerSource.qml`, `WeatherSource.qml`/`WeatherCard.qml`/`weather.js`, `ClipboardTab.qml`, `NotesTab.qml`, `TodoList.qml`, `ShelfTab.qml`, `QuickLinksTab.qml`, `ColorTab.qml`, `JobsModel.qml`, `NotificationHistory.qml`, `UpdatesTab.qml`, `SystemTab.qml`, `Slide.qml`/`TourCard.qml`/`PillMenu.qml`/`PeekSeekBar.qml`/`LivePosition.qml` |
| `qml/MprisPlayers.qml` | **Satu-satunya file** yang mengimpor `org.kde.plasma.private.mpris`; jaga isolasi ini |
| `qml/SoundSource.qml` | Mengimpor `org.kde.plasma.private.volume` (plasma-pa/plasma-workspace) untuk output/input/app streams; monitor level hanya saat dibutuhkan |

### 3.4 Data, shader, packaging, test

- `data/kwin/fullscreen.js` — KWin script: lapor `reportFullScreen`/`reportActivated` dan jaga
  island tetap di atas panel dock lain (`keepIslandOnTop`).
- `data/dynamic-island.desktop.in` — template desktop entry (Exec diisi CMake install full bindir).
- `data/adzan.ogg`, `data/prayer.svg`, `shaders/*.frag` — aset resource.
- `packaging/aur/` — packaging upstream (jangan diubah tanpa alasan).
- `tests/` — 24 file test QML + 15 file test C++ (detail di bagian 12).
- `CMakeLists.txt` — daftar `SOURCES`, `QML_FILES`, resource KWin/shader, semua target test.

---

## 4. Alur startup dan shutdown

### 4.1 Startup

1. `main(argc, argv)` memeriksa argumen `--restore-plasma` **sebelum** membuat `QApplication`.
   Mode ini membuat `InstanceGuard`; jika island masih jalan → gagal (exit 1) dengan pesan;
   jika tidak → `PlasmaSettings::restoreSavedState()` tanpa display.
2. `InstanceGuard guard; guard.tryLock()` mengambil lock `QLockFile` di runtime dir sebelum
   konek Wayland. Instance kedua keluar cepat dengan pesan (exit 0), tidak menggambar window kedua.
3. Buat `QApplication` (bukan `QGuiApplication`; settings window butuh QtWidgets):
   - `setDesktopFileName("dynamic-island")` — dasar KGlobalAccel/System Settings.
   - `setApplicationName("dynamic-island")`, display name `"Dynamic Island"`.
4. `installQuitSignalHandlers(app)`:
   - `socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC)` nonblocking;
   - handler sinyal hanya menulis satu byte (async-signal-safe);
   - `QSocketNotifier` membaca byte → `QCoreApplication::quit()`;
   - menangkap `SIGTERM`, `SIGINT`, `SIGHUP`, `SIGQUIT`.
5. `aboutToQuit` → `PlasmaSettings::restoreSavedState()` (kembalikan OSD/popup Plasma).
   `setQuitOnLastWindowClosed(false)` agar menutup settings tidak mematikan island.
6. `QQmlApplicationEngine` load `Island/Main` (`qml/Main.qml`). Jika root gagal: panggil restore
   dan exit 1.
7. Ambil `QQuickWindow` root, pasang LayerShellQt:
   - `scope = "dock"` (agar tidak dianggap window normal, aman dari Show Desktop);
   - `layer = LayerTop` awal; nanti bisa `LayerOverlay` saat `island.wantsFront` (fullscreen);
   - `anchor = AnchorTop`, `exclusiveZone = -1` (tidak didorong panel dock lain);
   - `keyboardInteractivity = None` awal; diatur `InputRegion.setKeyboard()` saat butuh;
   - margin 0;
   - `closeOnDismissed = false` agar window tetap hidup saat compositor menutup layer surface
     karena outputnya hilang (mis. monitor dicabut), lalu `Screens` bisa memindahkannya ke
     monitor lain.
   - Pemilihan layar (monitor pilihan atau default `QGuiApplication::primaryScreen()`) dilakukan
     dari `Main.qml` lewat `Screens.apply(root, prefs.display.screen)` sebelum `show()`, bukan
     lagi di `main.cpp`; ini juga mengatasi Qt memilih layar koordinat (0,0) yang bisa berbeda
     dari layar primer Qt pada multi-monitor.
8. `window->show()`, masuk event loop Qt.
9. QML `Main.qml` `Component.onCompleted`:
   - `applyScreen()` → `Screens.apply(root, prefs.display.screen)` (memasang screen window +
     layer sebelum `main.cpp` memanggil `show()`), lalu `WallClock.resync()`;
   - `todoStore.importLegacy()` (migrasi sekali);
   - `PlasmaSettings.setOsdEnabled(!prefs.show.levels)`;
   - `PlasmaSettings.setPopupsEnabled(!prefs.show.notifications)`;
   - update input region/blur.
10. `Prefs` memuat `~/.config/dynamic-island.conf` via `QtCore.Settings`. `AppConfig` sudah
    memastikan file ada dan `0600`.
11. Watcher/layanan mulai: `NotificationWatcher`, `PowerProfileWatcher`, `BluetoothWatcher`,
    `CapsLockWatcher` (enabled jika `prefs.show.levels`), `CameraWatcher` (enabled jika
    `prefs.show.privacy`), `FullScreenWatcher` (enabled true, `screenName` dari `root.screen.name`
    sehingga mengikuti monitor terpilih), `Screens` (singleton pemantau monitor), `PanelShortcut`,
    `JobWatcher` (enabled `prefs.show.jobs`), `UpdatesWatcher` (enabled kondisi
    tab/idle), `MprisPlayers`, `SoundSource`, `SystemStatus` (refresh awal), `SystemStats` (malas),
    timer lokal seperti refresh baterai 20 detik, cek edit mode 1 detik.

### 4.2 Shutdown normal

- Sinyal quit (SIGTERM/SIGINT/SIGHUP/SIGQUIT), menu/aksi quit, atau sesi logout → `aboutToQuit`.
- `PlasmaSettings::restoreSavedState()`:
  - jika `plasma-state.json` ada, buka state, restore key yang pernah diubah, hapus file state
    setelah sukses;
  - `Main.qml Component.onDestruction` juga memanggil `PlasmaSettings.restoreAll()` sebagai
    fallback saat teardown QML.
- `InstanceGuard` destructor melepas lock; `FullScreenWatcher` destructor unload script KWin;
  connection monitor ditutup.
- **SIGKILL / crash** tidak menjalankan restore. State file tetap ada; start berikutnya
  `PlasmaSettings` constructor memuat state lama, memulihkan Plasma dulu, lalu caller menerapkan
  suppression baru berdasarkan setting pengguna saat ini. Manual tanpa display:
  `~/.local/bin/dynamic-island --restore-plasma` (hanya saat island tidak berjalan).

---

## 5. Jendela, LayerShell, input, blur, dan multi-monitor

- Root QML `Window` berukuran `900×460` transparan, `visible: false` awalnya, frameless.
  Window ini kanvas; bentuk island kecil di dalamnya diatur `Island.qml`.
- `Island.qml` menghitung `inputRect: Qt.rect(x, y, width, height)` dan `Main.qml` memanggil
  `InputRegion.set(root, island.inputRect)` + `InputRegion.setBlur(...)` saat rect/ukuran berubah.
- `InputRegion.set` memakai `QWindow::setMask(QRegion(rect))`; di Qt Wayland ini mengatur input
  region surface sehingga klik di luar pill jatuh ke panel di bawahnya. Rect kosong dijadikan
  `1×1` (mask kosong membuat seluruh window menangkap klik).
- `InputRegion.setBlur` memakai `KWindowEffects::enableBlurBehind` dengan region rounded dari
  `QPainterPath`; aktif hanya jika `blurBehind && translucent && height > 0.5`.
- `InputRegion.setKeyboard(root, wantsKeyboard, openedByKeyboard)`:
  - default `KeyboardInteractivityNone` (tidak merebut keyboard);
  - `OnDemand` saat panel butuh keyboard (mis. catatan/search);
  - `Exclusive` saat dibuka lewat shortcut keyboard agar fokus langsung didapat.
- `Main.qml` binding `onWantsKeyboardChanged`/`onOpenedByKeyboardChanged` memanggilnya.
- Popup quick (Wi-Fi/Bluetooth) ditambatkan di bawah tombolnya; `HomePanel.quickPopupNeed`
  menghitung `quickSlot.y + popupBottom + 6` dan `Island.sizes.open` memakai
  `max(fitHeight, quickPopupNeed) + 14 + 18` untuk semua tab. Daftar popup dibatasi 220 px dan
  error 4 baris sehingga tinggi island tetap ≤454 px di kanvas `900×460`; field password Wi-Fi
  membuat `wantsKeyboard`/`typing` aktif selama prompt terbuka.
- `Island.wantsFront = coveredByFullScreen && (open || alert !== null || height > 0.5)`;
  `Main.qml` memanggil `InputRegion.setLayer(root, wantsFront)` → `LayerOverlay` saat perlu
  tampil di atas aplikasi fullscreen, selain itu `LayerTop`.
- Saat fullscreen di layar island (`FullScreenWatcher.active`) dan mode `idle`/`compact`/`peek`,
  `Island.tucked` true → pill menyusut jadi sliver tinggi 0 di tepi atas; alert tetap bisa tumbuh
  sesuai gating fullscreen.
- **Pemilihan monitor (`Screens`)**: `Main.qml` memanggil `Screens.apply(root, prefs.display.screen)`
  saat `Component.onCompleted`, saat `prefs.display.screen` berubah, dan saat
  `Screens.screensChanged` (hotplug/perubahan primer/resolusi). `Screens` adalah singleton Qt/QML
  yang memantau `QGuiApplication::screenAdded`, `screenRemoved`, `primaryScreenChanged`, dan
  `QScreen::geometryChanged` lalu menggabungkan refresh lewat `QTimer::singleShot(0)` (tanpa polling,
  tanpa timer berkala); daftar `screens` berisi `{ name, model, width, height, primary }` yang
  diurutkan berdasarkan nama konektor. `resolve(preferred, available, primary)` memilih nama
  monitor tersimpan bila masih ada, jika tidak kembali ke primary, lalu monitor pertama;
  `prefs.display.screen` (`""` = otomatis/primer) disimpan di grup `display` QSettings dan ikut
  di-reset.
- `Screens.applyToWindow()` memasang `QWindow::setScreen(target)` dan `LayerShellQt::Window::setScreen(target)`.
  Layer-shell memilih `wl_output` hanya saat `zwlr_layer_surface_v1` dibuat di konstruktor
  `QWaylandLayerSurface`, jadi bila window terlihat dan target berubah, window di-hide (Qt
  menghancurkan shell surface) lalu di-show lagi untuk membuat surface baru pada monitor target.
  Bila window dan layer sudah di target, fungsi ini no-op. `LayerShellQt::Window::setCloseOnDismissed(false)`
  mencegah `QWindow::close()` saat compositor mengirim event `closed` karena output hilang,
  sehingga `screensChanged` berikutnya dapat me-remap island. `FullScreenWatcher` membandingkan
  `output` laporan KWin dengan `screenName` (`root.screen.name`) yang otomatis mengikuti monitor
  terpilih, agar fullscreen di monitor lain tidak menutupi island.
- **Display page di Settings**: `SettingsWindow` menerima `screenList: Screens.screens` dari
  `Main.qml` (dapat diinjeksi di test) dan menampilkan ComboBox `monitorPicker` berisi opsi
  otonom dari `logic.js` (`screenChoices`, `screenConnected`): **Primary display (automatic)**
  lalu setiap monitor dengan nama konektor, model, resolusi, dan penanda primary Qt. Pilihan
  disimpan ke `prefs.display.screen`; jika monitor terpilih tidak ada di daftar, ComboBox kembali
  ke opsi otomatis dan label `monitorMissing` menjelaskan fallback tanpa menghapus preferensi.

---

## 6. Alur data QML dan alert pipeline

### 6.1 Composition root

`qml/Main.qml` adalah tempat semua komponen disatukan:

- Sumber C++ yang dibuat di QML: `MprisPlayers`, `SoundSource`, `ClipboardHistory`, `NotesStore`,
  `TodoStore`, `NotificationLog`, `NotificationHistory`, `NotificationWatcher`, `PowerProfileWatcher`,
  `WifiNetworks`, `BluetoothWatcher`, `JobWatcher` + `JobsModel`, watcher lain, `PanelShortcut`,
  `FullScreenWatcher`, `PlayerSource`, `LyricsSource`, `PrayerSource`, `WeatherSource`,
  `UpdatesWatcher`, `CalendarSource`, `WallClock`, dll.
- Sumber itu di-bind ke `Island` (lebar, tinggi, tema, prefs, data, `wallClock`, `status`/`wifiNetworks`/
  `bluetoothWatcher`) dan ke `SettingsWindow`.
- `Main.qml` juga memegang:
  - `root.alert(a, ms)` — satu-satunya gerbang masuk alert ke pill tertutup;
  - `queuedAlerts`, `queueAlert()`, `urgentAlert()`, `flushAlerts()` untuk alert yang menunggu;
  - timer perilaku di `Main.qml`: timer sekali jalan `levelsReady` (3 detik) dan tour (4 detik),
    timer yang hanya hidup saat setting/fitur aktif (internet 60 detik saat Wi-Fi + `show.internet`,
    disk 10 menit saat `show.disk`, memori/panas 15 detik saat `show.memory || show.heat`,
    event 30 detik saat kalender terkonfigurasi, gempa 2 menit saat Indonesia, salat 15 detik saat
    `prayer.enabled`, posisi MPRIS 2 detik saat lagu berjalan), backstop baterai 20 detik dan
    refresh edit mode Plasma 1 detik, serta timer menu DND/hide 1 jam yang hanya dijalankan oleh
    aksi pengguna;
  - sinyal/event sistem (`FullScreenWatcher.switched`, `SystemStatus.changed`, `CameraWatcher`,
    `SoundSource.recorders`, `CapsLockWatcher`, `PowerProfileWatcher`, dll).

### 6.2 State visual `Island.qml`

- `mode = L.islandState(activities.length > 0, hovered, open, alert !== null, menuOpen, tourActive)`
  → `idle`, `compact`, `peek`, `alert`, `menu`, `tour`, atau `open`.
- Ukuran:
  - `idle`: `idleWidth` (default 180) + indikator + chip history, tinggi `barHeight` (default 32);
  - `compact`: `compactWidth` (260) / `compactPillWidth` jika lyric line, tinggi `barHeight`;
  - `peek`: 330 atau 390 (musik) / 360 (jobs), tinggi 60 (atau sesuai job rows);
  - `alert`: `L.alertSize(kind, barHeight, cornerRadius, alert, alertView.notificationHeight)`;
    notifikasi yang di-hover memakai tinggi hasil `L.notificationLayout(textColumn.height,
    hasButtons, maxAlertHeight)`, dengan `maxAlertHeight = parent.height - y - 8` (0 berarti tanpa
    batas);
  - `menu`: 290 × (16 + rows×36), `tour`: 420×116;
  - `open`: 860 × (`max(fitHeight, quickPopupNeed)` + 14 + 18, baseline 388+32 tanpa popup);
  - `tucked` (fullscreen/`hiddenByUser` saat idle/compact/peek): sliver `sliverWidth × 0`.
- `showAlert(a, ms)`: set `sliverWidth = alertSize(...).w * 0.4`, set `alert = a`, mulai ulang
  `alertTimer` dengan durasi `ms`; saat timer habis `alert = null`. Notifikasi bisa ditahan selama
  `island.hovered`; `AlertView.expanded` mengikuti hover (hanya berlaku saat alert notification
  tampil), dan timer `openOnHover` tidak jalan saat `mode === "alert"` agar hover pada notifikasi
  tidak membuka panel.
- Membuka panel (`open`) menghapus `alert` dan `menuOpen`; menutup panel reset `openedByKeyboard`,
  `touched`, `requestedTab`.
- **Jam (`WallClock`):** `Island.wallClock` (singleton C++ di `Main.qml`, fake di test) hanya
  aktif saat `(mode === "idle" && idleMode === "glances" && !tucked) || open`. Bind `active`
  menyalakan `QTimer` 15 detik dan langsung memancarkan `tick()` saat aktif kembali; handler
  `tick()` me-refresh glance saat idle dan memanggil `HomePanel.refreshClock()` saat panel ada.
  Perpindahan mode ke `idle` juga memanggil `refreshGlance()` agar tidak menunggu tick, dan
  `Main.applyScreen()` memanggil `WallClock.resync()` setelah surface LayerShell dipetakan ulang.
  Saat tidak dibutuhkan timer berhenti total; tidak ada `Timer` QML glance/panel lagi.

### 6.3 Quick buttons: Wi-Fi dan Bluetooth

- **Klik:** tombol cepat Wi-Fi/Bluetooth di `QuickButtons.qml` membuka popup dengan klik kiri;
  klik kanan memanggil `status.setWifi(bool)`/`status.setBluetooth(bool)` (`SystemStatus` tetap
  memakai `nmcli radio wifi` / `bluetoothctl power` untuk status cepat; menyalakan Bluetooth
  menjalankan `rfkill unblock bluetooth` lebih dulu karena BlueZ menolak `power on` selama
  adapter soft-blocked, dan langkah `bluetoothctl` tetap dijalankan bila `rfkill` tidak ada).
  Toggle radio di header popup memancarkan `powerRequested(bool)` dan lewat jalur yang sama.
  Tombol Volume tetap membuka tab mixer, scroll mengubah volume, klik kanan mute.
- **Siklus hidup popup:** `onAboutToShow` memanggil `backend.clearError()` dan `setActive(true)`;
  `onAboutToHide`/destroy memanggil `setActive(false)`. `WifiNetworks` hanya berlangganan sinyal
  NetworkManager, scan, dan refresh saat aktif; `BluetoothWatcher` hanya menjalankan discovery
  saat aktif (dihentikan saat popup tutup, timer discovery 15 detik). Wi-Fi password prompt
  meminta keyboard Island; teks password dibuang saat submit/batal/popup ditutup dan tidak pernah
  ditulis ke config/log. Karena `QQC.Popup` hidup di window overlay di luar pohon item `Island`,
  tiap popup mengekspos `popupHovered` dari `HoverHandler` pada `contentItem` (`margin:
  popup.padding`) yang diteruskan `QuickButtons.popupHovered` → `HomePanel.quickPopupHovered` →
  `Island.hovered`; ini menjaga `closeTimer` tidak menutup panel saat kursor berada di dalam
  popup dan otomatis bersih saat popup ditutup.
- **Wi-Fi (`WifiNetworks`):** baca `WirelessEnabled`, `Devices`, `AccessPoints` (maks 96 path),
  `ListConnections`/`GetSettings` untuk profil tersimpan (cache sampai ada sinyal Settings),
  dedup per SSID (connected dulu, lalu sinyal terkuat). `RequestScan` dibatasi/di-coalesce timer
  1.2 detik + batas 10 detik ketika aktif. Koneksi jaringan baru memakai
  `AddAndActivateConnection2` dengan `NmSettings` yang dibangun dari flag keamanan AP (WPA/WPA2/
  WPA3-SAE: `psk` 8–63 atau 64 hex; WEP: key/hex/passphrase; OWE/Enhanced Open tanpa password;
  enterprise hanya memakai profil tersimpan). Profil tersimpan tanpa password baru langsung
  `ActivateConnection`; password baru disimpan lewat `GetSettings` → `updateSettings` (`Update2`)
  → `ActivateConnection`. Disconnect memakai `Device.Disconnect`. Watcher koneksi memantau state
  ActiveConnection + timeout 30 detik, lalu memetakan error NetworkManager/D-Bus ke pesan singkat.
- **Bluetooth (`BluetoothWatcher`):** `deviceList()` memuat perangkat connected/paired/trusted
  dan perangkat discovered bernama saat adapter powered; data `allDevices` berisi path, nama,
  address, icon, connected/paired/bonded/trusted, battery, dan RSSI. Aksi Connect memakai
  `org.bluez.Device1.Connect` D-Bus (timeout 30 detik), Disconnect memakai `Disconnect`; perangkat
  belum paired dipair dulu lewat `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>`
  dengan argumen terstruktur (tanpa shell, address divalidasi regex MAC 6 byte) lalu connect
  setelah 250 ms. Error BlueZ/D-Bus dipetakan ke pesan singkat; `busyPath` mencegah aksi ganda.
  Alert koneksi (`deviceChanged`) selalu membaca ulang `Connected` dari `GetAll` BlueZ (bukan
  memakai bool `PropertiesChanged` yang bisa basi), di-dedup terhadap state terakhir per path,
  dan memakai token per path agar laporan lama dibatalkan oleh perubahan berikutnya; perangkat
  yang sudah terhubung saat startup menjadi baseline tanpa alert. Kegagalan aksi eksplisit
  (`connectDevice`/`pairThenConnect`/`connectNow`/`disconnectDevice`) memancarkan
  `deviceActionFailed` dengan `status: "failed"`, `connected: false`, dan pesan error yang
  dipetakan (`describeError` juga membaca detail di dalam `org.bluez.Error.Failed`); sukses hanya
  diumumkan setelah `Connected` benar-benar `true`.
- **Tampilan/test:** `WifiPopup.qml`/`BluetoothDevices.qml` memakai `QQC.Popup` bertema island
  (palet sama, header uppercase, tombol radio/refresh, baris 46 px, hover, action). Karena popup
  dirender di window overlay di luar item tree `Island`, `QuickButtons.qml` meneruskan
  `palette: quick.palette` secara eksplisit; background, border, teks, hover, dan accent popup
  mengikuti tema gelap/terang, custom colour, dan accent Island dan berubah langsung saat tema
  berganti. Semua kontrol penting punya `objectName` dan diuji lewat
  `tests/tst_wifipopup.qml`, `tests/tst_btdevices.qml`, `tests/tst_quickbuttons.qml`, serta
  integrasi di `tests/tst_island.qml`.

### 6.4 Gerbang alert di `Main.qml`

```text
event / watcher / timer
        │
        ├─ cek setting fitur terkait (prefs.show.*, dll)
        ├─ cek panel terbuka (island.open) untuk alert yang tidak boleh dobel
        ├─ DND (SystemStatus.dndActive(fullScreen.active)) untuk notifikasi/job/event tertentu
        ├─ prayer alert aktif? level-style kinds (volume, brightness, microphone, capslock, numlock, profile)
        │  dibuang; alert lain di-queue; prayer diutamakan
        ▼
root.alert(a, ms)
        ├─ fullScreen.active && !L.fullScreenAllowed(a, f) → tolak (return false)
        ▼
island.showAlert(a, ms)
        ▼
AlertView.qml render sesuai a.kind
```

Perilaku kunci:

- `L.fullScreenAllowed(a, f)`:
  - `volume`, `brightness`, `microphone`, `capslock`, `numlock`, `profile` → `f.levels`
  - `job` → `f.jobs`; `privacy` → `f.privacy`; `device` → `f.devices`; `power` → `f.power`;
    `prayer` → `f.prayer`; `notification` → `allNotifications` atau urgent/keys/meeting
    (lihat implementasi `logic.js`); `event`/`quake`/`vpn`/`internet`/`disk`/`memory`/`heat`/`color`/
    `prayerSoon` dll mengikuti aturan masing-masing di `logic.js`.
- Alert yang masuk saat alert `prayer` masih tampil: alert level-style (`volume`, `brightness`,
  `microphone`, `capslock`, `numlock`, `profile`) dibuang karena akan basi; alert lain diantrikan.
- `root.alert()` menolak alert yang tidak diizinkan saat fullscreen; alert lain yang diqueue
  `flushAlerts()` mencoba lagi sampai berhasil/dibuang.
- Alert power profile (`PowerProfileWatcher`):
  - hanya jika `prefs.show.levels` dan `!island.open`;
  - durasi 2200 ms; `L.powerProfile(profile)` memetakan `power-saver`/`balanced`/`performance`
    (plus fallback title-case);
  - alert kind `"profile"` dirender `profileAlert` di `AlertView.qml`.
- Alert volume/brightness: `showLevel()` mensyaratkan `levelsReady` (timer 3 detik setelah start
  agar burst startup tidak memunculkan alert), `prefs.show.levels`, `!island.open`.
- Alert mikrofon mute/unmute: `Connections` pada `soundSource.defaultInput` (`onMutedChanged`)
  memanggil `root.alert(L.microphoneAlert(muted), 1500)` hanya jika `levelsReady`,
  `prefs.show.levels`, dan `!island.open`. Sumber event adalah properti `muted` pada
  `PulseObject` source input default (`org.kde.plasma.private.volume`), yang berubah saat tombol
  mute mikrofon laptop atau shortcut audio Plasma ditekan; tidak ada timer/polling baru.
- Alert Caps/Num Lock: `CapsLockWatcher` enabled oleh `prefs.show.levels`, butuh `levelsReady`,
  `!island.open`.
- Notifikasi: `NotificationWatcher.onNotified` selalu menyimpan history (jika history save),
  lalu jika `prefs.show.notifications`: `PlasmaSettings.hidePopupsFor(desktopEntry)`, dan tampil
  jika `!island.open && !SystemStatus.dndActive(fullScreen.active)`.
- Job: `JobsModel.onFinished` dan `onFailed` → `queueAlert` (keduanya hanya jika !DND); UI jobs
  tampil sebagai activity tersendiri.
- Charger: `SystemStatus.charging` berubah + `levelsReady` + `prefs.show.power` + `!island.open`
  → alert `power` 3000 ms.
- Privacy mic/camera: hanya `prefs.show.privacy && !island.open` setelah `levelsReady`, lewat
  `queueAlert` 3000 ms untuk setiap transisi `L.privacyChanges(last, now)` (`on: true` saat app
  mulai memakai, `on: false` saat berhenti); mulai saat startup hanya direkam tanpa alert.
- Bluetooth alert: `deviceChanged` (connected/disconnected) dan `deviceActionFailed` (failed)
  masuk lewat `queueAlert` (4000/5000 ms) hanya jika `prefs.show.devices && !island.open`;
  semuanya melewati gating fullscreen `device` (`prefs.fullScreen.devices`).
- VPN: `levelsReady && prefs.show.vpn` → queue alert on/off.
- Event/quake/internet/disk/memory/heat/prayer/prayerSoon/color: masing-masing punya handler di
  `Main.qml` dengan gating setting/prefs terkait; lihat sumber saat mengubah.

### 6.5 Alert kinds, ukuran, dan durasi (lihat `qml/logic.js` + `AlertView.qml` + `Main.qml`)

Ukuran berasal dari `L.alertSize(kind, barHeight, radius, a, notificationHeight)`:

- `notification`: 400 × 64 (400 × 100 jika punya tombol aksi) saat teks tidak di-hover. Saat
  hover, `L.notificationLayout(textHeight, hasButtons, maxHeight)` membungkus judul/isi dan
  menaikkan tinggi kartu (lebar tetap 400), dibatasi `maxAlertHeight` agar tetap di dalam kanvas;
  bila teks lebih tinggi dari batas, `notificationAlert` menjadi viewport ter-clip dengan
  `scrollY` dan `notificationScrollbar`, dan wheel menggulir teks alih-alih volume. Durasi 5000
  ms; tombol aksi & default click; teks pendek tetap 64/100 saat hover.
- `job`: 400 × 64, durasi 4000 ms.
- `device`: 330 × 72, durasi 4000 ms (failed 5000 ms; badge error + pesan error, tanpa ceklis);
  state `connected`/`disconnected`/`failed` eksplisit, fallback `connected` untuk alert lama.
- `privacy`, `internet`, `disk`, `event`, `quake`, `vpn`, `memory`, `heat`: 330 × `barHeight`;
  `privacy` memakai `on` (`is using` / `stopped using`) dengan ikon mikrofon/kamera menyala atau
  mute/off.
- `microphone`: 300 × `barHeight`, ikon `microphone-sensitivity-muted-symbolic` amber
  (`#ff9f0a`) + "Microphone muted" atau `audio-input-microphone-symbolic` hijau (`#30d158`) +
  "Microphone unmuted"; `muted` boolean.
- `profile`: 300 × `barHeight`, ikon berwarna + label + hint "Power profile"; durasi 2200 ms.
- Semua kind lain (termasuk `volume`, `brightness`, `power`, `capslock`, `numlock`, `color`,
  `prayer`, `prayerSoon`): 300 × `barHeight`.
- Durasi dari pemanggil di `Main.qml`: `volume`/`brightness`/`microphone`/`capslock`/`numlock`
  1500 ms; `power` 3000 ms; `privacy` 3000 ms; `vpn` on 3000 ms / off 4000 ms; `internet` up
  2500 ms / down 4000 ms; `disk` 5000 ms; `memory`/`heat` 6000 ms; `event`/`quake` 8000 ms;
  `prayerSoon` 5000 ms; `prayer` 600000 ms saat adzan berbunyi (tanpa suara 5000 ms); `color`
  2500 ms.
- Semua label/teks harus memakai elide/batas lebar agar tidak merusak layout pill.

### 6.6 Alert dan riwayat notifikasi (`AlertView.qml`, `NotificationsTab.qml`)

- Alert notifikasi 400 × 64 (400 × 100 dengan tombol aksi) saat tertutup/teks pendek. Tile ikon
  aplikasi 38 × 38 (radius 11, tint halus + border) berada di kiri kolom teks; kolom berisi nama
  aplikasi (`notificationApp`) + `now` di baris atas, judul (`alertTitle`), dan isi (`alertBody`)
  yang elide saat tidak di-hover. `notificationUrgencyDot` dan border tile berwarna merah tampil
  saat `urgency >= 2`. Jika ada tombol aksi, `notificationDivider` memisahkan teks dari
  `notificationButtons`; tombol `notificationButtonN` setinggi 28 px dan sejajar kolom teks.
- Saat pointer berada di alert (`Island.hovered` → `AlertView.expanded`), `alertTitle` dan
  `alertBody` memakai `Text.Wrap`/`ElideNone`; `textColumn.height` menentukan tinggi kartu lewat
  `L.notificationLayout` sehingga teks pendek tidak berubah ukuran dan teks panjang tumbuh rapi.
  `notificationAlert` ber-anchor penuh dengan `clip: true` dan `contentHeight`, ikon tetap di
  atas saat teks membungkus, sedangkan divider/tombol tetap di bawah. Bila tinggi yang diinginkan
  melebihi `maxAlertHeight`, tinggi dijepit, `notificationScrollbar` tampil, dan `WheelHandler`
  menggulir `scrollY` tanpa meneruskan event ke pengatur volume Island. Tombol aksi tetap bisa
  diklik saat kartu diperluas; keluar dari hover mengembalikan ukuran/elide semula. Test:
  `test_notification_hover_expands_long_text`,
  `test_notification_hover_expands_with_buttons`,
  `test_notification_hover_short_stays_compact`,
  `test_notification_hover_clamps_and_scrolls`, dan `test_open_on_hover_waits_for_notification`
  di `tests/tst_island.qml`; `test_notification_layout`/`test_alert_size` di `tests/tst_logic.qml`.
- `NotificationsTab` memakai header 32 px: judul "Notifications", badge `notifHeader`
  (`N new` / `all seen`), dan tombol pill `notifClear` setinggi 30 px dengan ikon
  `edit-clear-all-symbolic`. Kartu aplikasi dua kolom ber-radius 18 dengan border tipis,
  tile ikon 28 px, nama aplikasi, dan badge jumlah baris. Baris `notifRow` setinggi 54 px
  dengan radius 12 dan hover `alternateBase`, berisi titik baru (`notifDot`), judul, isi,
  waktu (`notifTime`), serta ruang tombol hapus `notifRemove` 22 px yang tampil saat hover.
  Empty state `notifEmpty` memakai bubble ikon + `notifEmptyTitle`.
- Warna amber badge/titik memakai `newColor`: `#ffb340` di tema gelap dan `#9a5b00` di tema
  terang, dipilih dari `L.wantsDarkText(palette.window)` agar tetap terbaca.

---

## 7. Integrasi KDE Plasma, KWin, D-Bus, dan global shortcut

### 7.1 Suppression OSD/popup Plasma (`PlasmaSettings`)

Tujuan: saat `Show → levels` aktif, island menggantikan kotak OSD volume/brightness/microphone
mute/power profile Plasma; saat `Show → notifications` aktif, island menggantikan popup
notifikasi Plasma. Tetapi
setting asli pengguna **tidak boleh hilang**.

- State recovery default: `~/.local/share/dynamic-island/plasma-state.json` (folder parent
  `0700`, file `0600`, atomik `QSaveFile`). Format JSON object (dengan `"version": 1`):
  - `"osd": {"present": bool, "value": bool}`
  - `"popups": {"active": bool, "apps": {"<desktopEntry>": {"present": bool, "value": bool}}}`
- `setOsdEnabled(false)` → `suppressOsd()`:
  - baca `~/.config/plasmarc` grup `[OSD]` key `Enabled` (default true);
  - jika pengguna sudah `Enabled=false`, tidak ambil alih (tidak snapshot);
  - jika belum ada di snapshot, catat `present/value` **lalu** tulis snapshot; jika gagal tulis
    state → batalkan, jangan ubah Plasma;
  - baru tulis `Enabled=false` dengan `KConfig::Notify`, lalu `syncNow()`.
- `setPopupsEnabled(false)` → `suppressPopups()`:
  - baca `~/.config/plasmanotifyrc` grup `[Applications][<name>]` key `ShowPopups` (default true)
    untuk semua group yang ada; app yang sudah `false` tidak dimasukkan snapshot;
  - simpan snapshot; jika kosong tidak menulis file Plasma;
  - tulis `ShowPopups=false` untuk tiap app snapshot dengan Notify + `syncNow()`.
- `hidePopupsFor(desktopEntry)` saat notifikasi masuk untuk app baru: hanya jika popupsActive;
  snapshot key aslinya dulu, lalu tulis false. App yang sudah false/tercatat dilewati.
- Restore (`restoreOsd`/`restorePopups`/`restoreAll`):
  - tulis balik `Enabled` / `ShowPopups` sesuai `present` + `value`; jika key semula tidak ada,
    hapus key; jika group app jadi kosong dan tadinya tidak ada, hapus group;
  - `syncNow()` gagal → state **tidak** dihapus agar bisa dicoba lagi;
  - setelah sukses semua, tulis state (file dihapus jika `!hasSavedState()`).
- `PlasmaSettings` constructor memuat state lama saat startup; jika ada state tersisa (crash/kill),
  `restoreAll()` dulu sebelum caller menerapkan suppression baru.
- Test unit ada di `tests/cpp/tst_watchers.cpp` dengan `QTemporaryDir` (pilihan pengguna, OSD yang
  sudah off, crash recovery, permission, app baru).
- Jangan mengedit `plasmarc`/`plasmanotifyrc` manual saat island hidup.

### 7.2 Fullscreen watcher & KWin script

- `FullScreenWatcher` saat `enabled = true`:
  - `registerService("io.github.alnyz.DynamicIsland")`; jika gagal (instance lain) tidak load;
  - `registerObject("/FullScreen", this, ExportScriptableSlots)`;
  - salin resource `:/data/kwin/fullscreen.js` ke `QStandardPaths::CacheLocation/fullscreen.js`;
  - panggil `org.kde.KWin` `/Scripting` `org.kde.kwin.Scripting.unloadScript("dynamic-island-fullscreen")`
    (buang sisa crash), lalu `loadScript(path, name)` dan `run()`.
- Script `data/kwin/fullscreen.js`:
  - memantau `workspace.windowActivated`, `fullScreenChanged`, `outputChanged`, `closed`;
  - memanggil `reportActivated(output, fullScreen, resourceClass)` dan
    `reportFullScreen(output, fullScreen)` ke service/path/interface di atas;
  - `reportActivated` mengabaikan resourceClass kosong atau `dynamic-island` (agar panel sendiri
    tidak menutup panel);
  - menjaga island tetap di atas panel dock lain di stacking order (`keepIslandOnTop`).
- `FullScreenWatcher.update()`: `active = m_fullScreen && (screenName empty || output == screenName)`.
  `screenName` di-bind ke `root.screen.name`, jadi saat island dipindah monitor lewat `Screens`,
  watcher otomatis memantau monitor baru.
- Unload saat disabled/destruct: `unloadScript`, unregister object/service.
- `FullScreenWatcher.switched` → `Main.qml` menutup panel (`island.open = false`).
- `WindowActivator`: memakai `org.kde.KWin` `/Scripting` `loadScript` dengan file script unik
  `dynamic-island-activate-<pid>-<n>` di cache, JSON-quoted string (bukan interpolasi mentah),
  hapus/unload setelah 2 detik; validasi desktop entry `^[\w.-]+$`; fallback `gtk-launch` hanya
  jika `launch=true` dan script melapor `noWindow` ke `/WindowActivator`.

### 7.3 Global shortcuts

- `PanelShortcut` mendaftarkan dua `QAction` via KGlobalAccel dengan komponen desktop file name
  `dynamic-island`:
  - `Meta+N` → `activated()` → `island.toggleFromKeyboard()`;
  - `Meta+Shift+V` → `clipboardActivated()` → `island.openTabFromKeyboard("clipboard")`.
- Dapat diubah pengguna di **System Settings → Shortcuts → Dynamic Island**; KGlobalAccel menyimpan
  binding di `~/.config/kglobalshortcutsrc` grup `[dynamic-island]`.
- `Meta+B` bukan shortcut island; itu shortcut PowerDevil (`org_kde_powerdevil` → `powerProfile`)
  yang memanggil OSD Plasma, lalu dipantau `PowerProfileWatcher`.

### 7.4 Watcher D-Bus berbasis monitor libdbus

Prinsip: `NotificationWatcher`, `JobWatcher`, `PowerProfileWatcher` memakai koneksi privat
`dbus_bus_get_private(DBUS_BUS_SESSION)` lalu memanggil `BecomeMonitor` dengan aturan spesifik.
Koneksi monitor **tidak boleh mengirim pesan** setelah menjadi monitor; karena QtDBus tidak
menjamin itu, watcher memakai libdbus langsung. Filter membaca pesan dan `QSocketNotifier` memicu
`read_write` + `dispatch`.

| Watcher | Aturan monitor | Output / aksi |
|---|---|---|
| `NotificationWatcher` | `method_call` interface `org.freedesktop.Notifications` member `Notify`; `method_return` sender `org.freedesktop.Notifications` | `notified` setelah deskripsi; jika ada aksi/tombol tunggu reply id maks 300ms (key `sender serial`); `invokeAction(serverId,key)` memanggil Plasma `org.kde.NotificationManager.InvokeAction` via `QDBusMessage` async (bukan koneksi monitor) |
| `JobWatcher` | `method_call` `org.kde.JobViewV3` update/terminate; signal `NameOwnerChanged` | `updated(key, props)` (hanya string/bool/int), `ended(key, code, error)`, `ownerGone(sender)` |
| `PowerProfileWatcher` | `method_call` interface `org.kde.osdService` member `powerProfileChanged` | validasi destination `org.kde.plasmashell` + path `/org/kde/osdService` + arg pertama string non-kosong; emit `profileChanged(profile)` |

Semua watcher menangani kegagalan koneksi/monitor dengan `qWarning` dan kembali diam (fitur
terkait tidak fatal).

### 7.5 MPRIS, volume, audio, brightness

- `qml/MprisPlayers.qml` satu-satunya pengguna `org.kde.plasma.private.mpris`.
- `qml/SoundSource.qml` memakai `org.kde.plasma.private.volume`; hanya memonitor mic saat tab
  mixer terlihat (`monitorMic`), hanya output saat `wantsLevel` dan bars live. `defaultInput`
  juga dipakai `Main.qml` untuk mendeteksi perubahan `muted` source input default dari tombol
  mute mikrofon laptop atau shortcut audio Plasma.
- `MprisSeeks` (`src/mpriseeks.{h,cpp}`) melengkapi posisi player lewat D-Bus MPRIS: mendengar
  `Seeked`, lalu async `Properties.Get` untuk `Identity`/`Metadata`/`Position`; cache service per
  `identity + title`, tidak memblokir UI.
- `SystemStatus` membaca brightness lewat D-Bus `org.kde.ScreenBrightness`
  (`BrightnessChanged`), volume via `wpctl`/plasma-pa, dll.

### 7.6 Source data Plasma/system lain

- `SystemStatus`:
  - system bus: `org.freedesktop.UPower` (charger/battery via `PropertiesChanged`),
    `org.freedesktop.NetworkManager` (VPN `PropertiesChanged`);
  - session bus: `org.kde.ScreenBrightness` (brightness), `org.freedesktop.ScreenSaver`,
    `org.freedesktop.Notifications` (DND/keep-awake), KIdleTime untuk deteksi idle;
  - membaca `/sys` baterai (`BAT0`/supplies), `/proc/meminfo`, `/sys/class/hwmon` suhu CPU,
    `QStorageInfo`, `QSettings` `plasmanotifyrc` untuk DND tray, `QProcess` untuk `wpctl`, `nmcli`,
    `bluetoothctl`, `spectacle`, `loginctl`, `plasma-systemmonitor`, `filelight`, `konsole`.
- `BluetoothWatcher`: BlueZ `GetManagedObjects` + `PropertiesChanged` (async, lewat QtDBus).
- `CapsLockWatcher`: sysfs `/sys/class/leds` polling 250ms hanya saat enabled.
- `CameraWatcher`: scan `/proc/<pid>/fd` (readlinkat) untuk `/dev/video*` tiap 3000 ms hanya saat
  `enabled`, dan berhenti + membersihkan daftar saat dimatikan.
- `UpdatesWatcher`: `checkupdates` tiap 30 menit saat enabled (plus settle 5 detik saat enable);
  `upgrade()` memilih `paru -Syu` / `yay -Syu` / `sudo pacman -Syu` dan membuka Konsole; aksi
  eksplisit pengguna.
- `SoundPlayer`: `pw-play` untuk adzan; file dicari di data dir.
- `Notifier.timerDone`: kirim Notify critical (`desktop-entry: dynamic-island`).

---

## 8. Penyimpanan, permission, dan privasi

| Path | Isi | Permission / mekanisme |
|---|---|---|
| `~/.config/dynamic-island.conf` | Semua setting QML (`Prefs`), termasuk URL iCal rahasia, data history/tools | `AppConfig` buat file `0600`; ditulis oleh `QtCore.Settings` |
| `~/.local/share/dynamic-island/plasma-state.json` | Snapshot recovery OSD + popup Plasma | folder `0700`, file `0600`, `QSaveFile` atomik; dihapus setelah restore lengkap |
| `~/.local/share/dynamic-island/clipboard/` | `history.json` + gambar PNG | folder `0700`, file `0600`, atomik `QSaveFile`; maks 50 unpinned + pinned; PNG dihapus saat item dihapus/dibersihkan |
| `~/.local/share/dynamic-island/notes/` | Satu `.txt` per catatan | folder `0700`, file `0600`, `QSaveFile`; ID divalidasi regex `^[0-9-]+$` (`NotesStore::pathFor`, cegah path traversal) |
| `~/.local/share/dynamic-island/todo.json` | Daftar To-Do | file `0600`, folder `0700`, atomik `QSaveFile` |
| `~/.local/share/dynamic-island/notifications.json` | Riwayat notifikasi | file `0600`, folder `0700`, `QSaveFile` |
| `~/.config/autostart/dynamic-island.desktop` | Autostart XDG | ditulis atomik `QSaveFile` saat toggle; Exec di-quote sesuai aturan Desktop Entry + escape KConfig |
| `$XDG_RUNTIME_DIR/dynamic-island.lock` | Lock single instance | `QLockFile`, otomatis dibersihkan Qt jika stale |
| `$XDG_CACHE_HOME/dynamic-island/` (biasanya `~/.cache/dynamic-island`) | Salinan `fullscreen.js`, script sementara `dynamic-island-activate-*.js` | Script aktivasi dihapus setelah 2 detik |
| `~/.local/bin/dynamic-island`, `~/.local/share/applications/dynamic-island.desktop`, `~/.local/share/dynamic-island/adzan.ogg` | Hasil `cmake --install` | user-level, tanpa sudo |

Catatan:
- Folder parent `dynamic-island` dirapatkan ke `0700`; file lama dari upstream dirapatkan saat
  dibaca/ditulis (lihat `notesstore`, `todostore`, `notificationlog`, `clipboardhistory`).
- File data yang rusak/tidak terbaca tidak boleh membuat aplikasi crash; store mengembalikan
  daftar kosong atau file backup dan meninggalkan data aman (lihat test `brokenFileIsAnEmptyList`,
  `testCorruptFile`).
- Jangan menambah field baru ke `dynamic-island.conf` tanpa mempertimbangkan `Prefs.reset()`:
  data pribadi (URL kalender, lastPlace, adzanFile, tools/links, colors, history known/lastSeen)
  tidak di-reset; setting tampilan/perilaku di-reset ke default.
- `AppConfig::quoteExec` meng-escape `"`, `\`, backtick, `$`, `%` dan baris baru, lalu menggandakan
  backslash untuk lapisan decode KConfig. Jangan menulis ulang logika quoting ini tanpa test
  `tst_appconfig` (termasuk path dengan karakter khusus).

---

## 9. Jaringan dan proses eksternal

Semua fitur jaringan bisa dimatikan di Settings (lihat README bagian Settings); tidak ada
telemetry.

| Tujuan | Data yang dikirim | Dipakai untuk |
|---|---|---|
| `api.open-meteo.com` (forecast), `geocoding-api.open-meteo.com` | koordinat/nama kota | cuaca + cari kota |
| `get.geojs.io/v1/ip/geo.json` | permintaan biasa (IP publik terlihat oleh server) | lokasi otomatis jika kota kosong |
| `api.bigdatacloud.net/data/reverse-geocode-client` | koordinat | nama kota jika IP lookup tidak memberi nama |
| `calendar.google.com/.../public/basic.ics` | request kalender publik | holiday country calendar |
| URL iCal pengguna | URL penuh (rahasia) | kalender acara pribadi |
| `lyrics-api.boidu.dev` (BetterLyrics + QQ), `lrc.red` | artist, title, durasi/ISRC seperlunya | lirik word-timed |
| `lrclib.net/api/...` | artist, title, album, durasi | fallback lirik |
| `itunes.apple.com/search` | artist + title | cari cover yang hilang |
| `data.bmkg.go.id/.../gempadirasakan.json` | request biasa | info gempa |
| `http://ping.archlinux.org/nm-check.txt` (HTTP polos) | request biasa | cek online/offline untuk alert internet |

Proses eksternal (dipanggil dengan argumen terstruktur, bukan shell): `wpctl`, `nmcli`,
`bluetoothctl`, `spectacle`, `loginctl`, `checkupdates`, `paru`/`yay`/`sudo pacman` (lewat
`konsole`), `konsole`, `filelight`, `pw-play`, `plasma-systemmonitor`, `gtk-launch`. Validasi
`gtk-launch` desktop entry memakai regex `^[\w.-]+$`. Script KWin di-quote dengan JSON.
Wi-Fi (daftar, scan, connect, disconnect, profil) memakai D-Bus sistem NetworkManager langsung;
`nmcli` hanya untuk status/toggle radio cepat di `SystemStatus`. Password Wi-Fi hanya dikirim
sebagai argumen secret D-Bus ke NetworkManager, tidak pernah lewat `QProcess`/shell atau log.
Pairing Bluetooth memakai `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>` dengan
MAC tervalidasi; connect/disconnect memakai D-Bus BlueZ.

---

## 10. Model performa

- Aplikasi event-driven: perubahan status datang dari sinyal D-Bus (UPower, NetworkManager,
  watcher libdbus, MPRIS), file/config, atau timer yang diaktifkan hanya saat fitur hidup.
- Kontrol pemakaian resource:
  - `SoundSource`: monitor stream audio hanya saat `wantsLevel` (pill compact + musik + liveBars)
    atau `monitorMic` (tab mixer); ada deteksi stream macet + cooldown daripada loop terus.
  - `SystemStats`: **tidak membaca apa pun sampai** QML `sample()` dipanggil oleh tab System;
    `reset()` saat tab ditutup; history dibatasi 30 sampel.
  - `CameraWatcher`/`CapsLockWatcher`/`UpdatesWatcher`/`JobWatcher` punya properti `enabled` dan
    berhenti total saat fitur dimatikan.
  - Animasi idle punya opsi `animateOnHoverOnly`; idle animation berhenti saat tidak relevan /
    user idle.
  - `CalendarSource`: parse berat di thread terpisah, cache hash dokumen, generation counter
    membuang hasil lama, timeout permintaan.
  - `NotificationWatcher`: koneksi monitor hanya menerima `Notify` + reply, bukan semua lalu lintas.
  - `PowerProfileWatcher`: monitor hanya satu method call OSD.
  - `WallClock`: satu `QTimer` event loop 15 detik yang hanya aktif saat glance idle terlihat
    atau panel terbuka; berhenti saat `tucked`/idle animation/tertutup, tidak polling.
  - `WifiNetworks`: langganan D-Bus, refresh/scan, dan cache profil hanya hidup saat popup Wi-Fi
    terbuka (`setActive`); scan di-coalesce dan daftar AP dibatasi 96 path; tidak ada polling.
  - `BluetoothWatcher`: daftar perangkat memakai `GetManagedObjects` + refresh di-coalesce 120 ms;
    discovery hanya saat popup Bluetooth terbuka, berhenti otomatis setelah 15 detik atau saat
    popup ditutup; tidak ada polling berkala.
  - Clipboard dibatasi 50 unpinned + pinned.
  - Timer/polling di `Main.qml` dan watcher memiliki gating `running`/`enabled` sesuai setelan
    atau visibilitas fitur (lihat bagian 4.1); jaga sifat ini saat menambah fitur.
  - `SystemStatus::SystemStatus()` memasang koneksi UPower/NetworkManager/ScreenBrightness dan
    KIdleTime 60 detik; refresh dilakukan event-driven, bukan poll penuh berkala.
- Aturan saat menambah fitur: jangan menambah timer periodik yang selalu hidup; jangan render
  ulang saat tidak terlihat; bind ke sinyal daripada polling; batasi list/ukuran; ukur CPU/memori
  sebelum-sesudah. Jika menambah animasi/timer, uji saat idle, hover, musik, dan tab terbuka.
- Untuk profiling cepat:
  ```sh
  top -p "$(pgrep -x dynamic-island)"
  # atau lihat konsumsi CPU/waktu proses dari systemd:
  systemctl --user show 'app-dynamic\x2disland@autostart.service' -p CPUUsageNSec,MemoryCurrent --no-pager
  ```
  Jangan menghentikan/mengubah beban kerja pengguna hanya untuk benchmark.

---

## 11. Model keamanan

- Aplikasi berjalan sebagai user biasa, tanpa sandbox, di sesi Wayland KDE. Ia membaca `/proc`,
  `/sys`, config pengguna, dan berbicara di session/system D-Bus. Tidak ada listener jaringan.
- Batas keamanan utama:
  1. **Data pribadi**: file config/data `0600`/`0700`, tulis atomik; jangan pernah menampilkan
     isi secret iCal/clipboard/catatan/riwayat notifikasi di log/output/commit.
  2. **Integritas Plasma**: hanya `PlasmaSettings` yang mengubah OSD/popup; snapshot sebelum tulis,
     restore pada exit/crash-next-start/`--restore-plasma`; jangan paksa aktifkan OSD yang sudah
     sengaja dimatikan pengguna.
  3. **Input eksternal**: argumen D-Bus divalidasi (destination/path/interface/member/tipe);
     `NotificationWatcher::describe` membersihkan HTML; `gtk-launch` regex; KWin script JSON quote;
     `QProcess` argumen terpisah (hindari `sh -c`).
  4. **Monitor D-Bus**: koneksi monitor read-only hanya untuk aturan spesifik; aksi balasan
     (seperti `InvokeAction` notifikasi) dikirim lewat jalur terpisah, bukan koneksi monitor.
  5. **File recovery Plasma**: `plasma-state.json` hanya berisi presence/boolean/nama desktop
     entry; tetap `0600`, folder `0700`; hapus saat restore berhasil.
  6. **Privasi jaringan**: semua fitur jaringan dapat dimatikan; data seminimal mungkin; tidak ada
     telemetry. Pertimbangkan HTTP polos `ping.archlinux.org` sebagai kebijakan yang sudah
     didokumentasikan.
  7. **Wi-Fi/Bluetooth**: password Wi-Fi hanya lewat secret D-Bus ke NetworkManager (tidak pernah
     ditulis island ke disk, dicetak di log, atau dimasukkan ke argumen proses); input password
     dibuang saat popup ditutup. Argumen `bluetoothctl` terstruktur dan MAC divalidasi; aksi
     D-Bus/BlueZ memakai timeout dan error yang dibatasi agar tidak memblokir UI.
- Selalu jalankan test permission (`tst_notes`, `tst_todo`, `tst_history`, `tst_clipboard`,
  `tst_appconfig`, test `PlasmaSettings` di `tst_watchers`) setelah mengubah penyimpanan.

---

## 12. Arsitektur test

- Total CTest: **16 test**:
  - `qml` — menjalankan **semua** file `tests/tst_*.qml` memakai `/usr/lib/qt6/bin/qmltestrunner`
    (grid `QT_QPA_PLATFORM=offscreen`), import modul `Island` dari `build/`.
  - 15 test C++: `cpp_mpriseeks` (dalam `dbus-run-session`), `cpp_systemstatus`, `cpp_systemstats`,
    `cpp_calendar`, `cpp_appconfig`, `cpp_instanceguard`, `cpp_clipboard`, `cpp_notes`, `cpp_todo`,
    `cpp_covercolor`, `cpp_blursettings`, `cpp_windowactivator`, `cpp_history`, `cpp_watchers`,
    `cpp_wifinetworks` (dalam `dbus-run-session`).
- Test QML utama:
  - `tests/tst_logic.qml` — fungsi murni `logic.js`: mapping, ukuran alert, gating fullscreen,
    parsing, tema, kontras, kontrak data, dll.
  - `tests/tst_island.qml` — perilaku visual/state Island dengan fake player/timer, termasuk
    ukuran & isi alert (mis. `test_profile_alert`, `test_microphone_mute_alert`) menggunakan
    `objectName`, hover notifikasi
    panjang (ekspansi, tombol aksi, clamp + scroll tanpa volume, notifikasi pendek tetap ringkas,
    `openOnHover` menunggu), hover popup quick Wi-Fi/Bluetooth yang menjaga panel tetap terbuka,
    pembersihan hover saat popup ditutup, dan palette popup quick yang mengikuti tema/custom
    colour/accent Island secara langsung.
  - `tests/tst_settings.qml` — SettingsWindow/search, label; test lain per fitur (`tst_timer`,
    `tst_prefs`, `tst_components`, `tst_jobs`, `tst_weather`, `tst_lyrics`, `tst_playersource`,
    `tst_notificationstab`, `tst_wifipopup`, `tst_btdevices`, `tst_quickbuttons`, dll) — total 24
    file `tests/tst_*.qml`. `tst_island` juga menguji tinggi popup quick Wi-Fi/Bluetooth tetap di
    dalam kanvas `900×460` dan input region mengikuti.
  - Test QML memakai window offscreen dan simulasi mouse QML; tidak boleh menyentuh layar asli.
- Test C++ fokus pada fungsi statis/murni dan watcher dengan pesan `DBusMessage` buatan, store
  dengan `QTemporaryDir`, serta `PlasmaSettings` dengan folder config palsu. `tst_wifinetworks`
  menguji validasi password/keamanan, `buildSettings`/`updateSettings`, dedup/urutan jaringan,
  pemetaan error, dan format wire `NmSettings` lewat `dbus-run-session`; `tst_watchers`
  menguji `BluetoothWatcher::deviceList`/`describeError`/`validAddress`. `tst_systemstatus`
  menaruh tool palsu (`rfkill`, `bluetoothctl`, `wpctl`, `nmcli`) di `PATH` sementara untuk
  memeriksa urutan `rfkill unblock bluetooth` → `bluetoothctl power on`/`off` dan refresh status.
- Test watcher live/D-Bus:
  - `cpp_watchers` membutuhkan session D-Bus asli untuk test `FullScreenWatcher` (nama
    `io.github.alnyz.DynamicIsland`) dan `NotificationWatcher`/`JobWatcher`/`PowerProfileWatcher`.
    Di sandbox, jalankan lewat `systemd-run --user` (atau `dbus-run-session` untuk bus privat
    jika tidak butuh bus asli).
  - `PowerProfileWatcher` test `powerProfileOsd`: konstruksi `DBusMessage` method call
    `org.kde.plasmashell` `/org/kde/osdService` `org.kde.osdService.powerProfileChanged` string
    `"performance"` → emit `profileChanged`; method lain/destination lain/tanpa argumen diabaikan.
- Menambah test baru C++: tambahkan file di `tests/cpp/`, target `qt_add_executable` + `add_test`
  di `CMakeLists.txt`; untuk watcher baru tambahkan source ke target `tst_watchers`.
- Menjalankan targeted:
  ```sh
  QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input tests/tst_logic.qml -import build
  QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input tests/tst_island.qml -import build
  ```
  (Jalankan di background; test `tst_island` bisa ~1 menit.)
- Jalankan penuh:
  ```sh
  systemd-run --user --wait --pipe --collect -q \
    -p WorkingDirectory=/home/raihan/Workspace/coders/plasma-dynamic-island \
    ctest --test-dir build --output-on-failure
  ```
  Hasil acuan terakhir (2026-12-21): **16/16 passed** (qml ~85 detik, total ~88 detik).

---

## 13. Kondisi lingkungan mesin pengguna (referensi operasional)

- Laptop CachyOS, KDE Plasma **6.8.4** Wayland, Qt **6.12.1**, KF **6.33**, CMake 4.5.1,
  GCC 16.2.1, Ninja.
- Dua output aktif: `HDMI-A-1` 1920×1080 di (0,0), `eDP-1` 1920×1080 di (0,1080).
  Probe 2026-12-21: `QGuiApplication::primaryScreen()` di sesi Wayland ini melaporkan `HDMI-A-1`
  (di (0,0)), sedangkan `kscreen-doctor`/KDE menandai `eDP-1` sebagai priority 1 (primary KDE).
  Kode memakai `QGuiApplication::primaryScreen()` sebagai default "Primary display (automatic)",
  sama dengan perilaku sebelum fitur pilihan monitor; memilih `eDP-1` di **Settings → Display**
  mem-pin island ke layar laptop. Jangan berasumsi Qt primary selalu sama dengan primary KDE.
- Instalasi user-level di `~/.local` (bukan `/usr`):
  - `/home/raihan/.local/bin/dynamic-island`
  - `/home/raihan/.local/share/applications/dynamic-island.desktop`
  - `/home/raihan/.local/share/dynamic-island/adzan.ogg`
  - autostart `~/.config/autostart/dynamic-island.desktop`
- Unit autostart generated: `app-dynamic\x2disland@autostart.service` (systemd user,
  `PartOf=graphical-session.target`, `ExecStart=:/home/raihan/.local/bin/dynamic-island`,
  `Restart=no`), sebelumnya ada drop-in `CPUWeight=10000`. Selalu quote nama unit di shell.
- Saat island berjalan:
  - `[OSD] Enabled=false` di `~/.config/plasmarc` (jika setting Show levels aktif dan OSD asli
    tadinya enabled);
  - `~/.local/share/dynamic-island/plasma-state.json` ada dengan mode `0600` sebagai recovery
    state; akan dihapus setelah stop normal/restore;
  - service D-Bus `io.github.alnyz.DynamicIsland` dimiliki proses island (FullScreenWatcher).
- Hardware yang relevan: sysfs mengekspos baterai `BAT1` (bukan `BAT0`), backlight
  `intel_backlight`, LED Caps/Num Lock ada, `coretemp` ada, GPU NVIDIA MX230 + Intel UHD 620
  (baris GPU upstream hanya membaca `amdgpu` sehingga tidak tampil; batasan upstream),
  `checkupdates` tersedia, koneksi via `eth0` (bukan Wi-Fi; alert internet khusus Wi-Fi tidak
  relevan; tidak ada `wlan0` sehingga scan/koneksi Wi-Fi live tidak dapat diuji di mesin ini),
  adapter Bluetooth tersedia tetapi biasanya powered off (scan/pair live tidak diuji tanpa
  menyalakannya), `plasma-pa`/`plasma-workspace` private QML module terpasang.
  Catatan batasan upstream: `SystemStatus` membaca path baterai tetap
  `/sys/class/power_supply/BAT0/`; di laptop ini baterai ada di `BAT1`, jadi pembacaan baterai
  upstream tidak menemukan baterai sampai path itu ditangani.
- Shortcut global diatur di KGlobalAccel; `Meta+B` milik PowerDevil (`org_kde_powerdevil`,
  action `powerProfile`), bukan shortcut island. Saat menguji `Meta+B` live: simpan profil
  sebelumnya (`currentProfile` D-Bus PPD), panggil `invokeShortcut`, lalu kembalikan profil
  semula lewat `setProfile`.

---

## 14. Batasan dan risiko yang diketahui

- `org.kde.plasma.private.mpris` dan `org.kde.plasma.private.volume` adalah API privat Plasma;
  update Plasma dapat mengubahnya. Jangan menyebarkan import itu ke file baru.
- Nama/API D-Bus Plasma (OSD `powerProfileChanged`, job tracker, notification manager) dapat
  berubah antar versi Plasma. Watcher gagal secara diam-diam; test/watch agar tidak crash.
- `powerprofilesctl set <profile>` atau perubahan profil otomatis tidak memanggil OSD Plasma;
  karena itu tidak dimirror oleh island (hanya OSD request dari shortcut/battery applet).
- `alertSize("profile")` 300×barHeight sengaja sama dengan volume/brightness; label/hint harus
  tetap muat di ukuran itu dan di semua tema (`themeColors`).
- Alerts level-style (`volume`, `brightness`, `microphone`, `capslock`, `numlock`, `profile`)
  dibuang saat alert adzan aktif agar tidak tampil basi; alert lain diantrikan.
- `PlasmaSettings::suppressPopups()` hanya menangani app yang sudah punya group di
  `plasmanotifyrc` saat start; app baru ditangani saat notifikasi pertamanya lewat
  `hidePopupsFor()` (popup pertama bisa masih muncul sesaat).
- `checkupdates`/upgrade hanya untuk paket repo (bukan AUR); upgrade dijalankan lewat Konsole
  sebagai aksi eksplisit pengguna.
- Jangan menganggap perubahan upstream otomatis cocok dengan fork; selalu selesaikan konflik
  dengan menjalankan test dan verifikasi live (lihat `AI_WORKFLOW.md` bagian sinkronisasi upstream).
