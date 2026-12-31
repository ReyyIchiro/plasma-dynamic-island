# Changelog Fork `plasma-dynamic-island`

Log perubahan fork pribadi `ReyyIchiro/plasma-dynamic-island` (di atas upstream
`Alnyz/dynamic-island`). Aturan lengkap dan format wajib ada di
[`AGENTS.md`](../AGENTS.md) dan [`docs/AI_WORKFLOW.md`](AI_WORKFLOW.md).

## Aturan entri

- **Setiap commit wajib menambah entri** di bagian atas (terbaru dulu).
- Gunakan format:

  ```md
  ## YYYY-MM-DD — <type>: <ringkasan>

  - **Perubahan:** ...
  - **Alasan/dampak:** ...
  - **Dokumen diperbarui:** ...
  - **Verifikasi:** <perintah + hasil ringkas>
  ```

- `<type>`: `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`, `chore`.
- Sertakan hash commit bila sudah ada; jangan mengklaim verifikasi yang tidak dijalankan.
- Jangan menulis data pribadi (URL iCal, clipboard, catatan, isi notifikasi) ke changelog.

---

## 2026-12-31 — feat: show microphone mute and unmute alerts

- **Perubahan:** `qml/logic.js` menambah `microphoneAlert(muted)`/`microphoneText(muted)`,
  memasukkan kind `microphone` ke `fullScreenAllowed()` (gating `f.levels`), dan
  `alertSize()` memakai ukuran kompak 300 × `barHeight`. `qml/Main.qml` mendengarkan
  `onMutedChanged` pada `soundSource.defaultInput` dan menampilkan alert 1500 ms lewat
  `root.alert()` hanya jika `levelsReady && prefs.show.levels && !island.open`; alert mikrofon
  juga dianggap level-style dan dibuang saat alert adzan sedang tampil. `qml/AlertView.qml`
  merender `microphoneAlert` dengan ikon `microphone-sensitivity-muted-symbolic` amber
  (`#ff9f0a`) + teks "Microphone muted" atau `audio-input-microphone-symbolic` hijau (`#30d158`)
  + teks "Microphone unmuted". `qml/SettingsWindow.qml` memperbarui label kategori menjadi
  "Volume, brightness, microphone mute and power profile". Test regresi baru:
  `test_microphone_alert` dan gating fullscreen di `tests/tst_logic.qml`,
  `test_microphone_mute_alert` di `tests/tst_island.qml`, serta pencarian label baru di
  `tests/tst_settings.qml` (sempat gagal sebelum implementasi).
- **Alasan/dampak:** tombol mute mikrofon laptop dan shortcut audio Plasma mengubah `muted`
  pada source input default; karena island menggantikan OSD Plasma saat kategori levels aktif,
  perubahan itu sebelumnya tidak menampilkan apa pun. Alert kini muncul event-driven tanpa
  timer/polling baru, mengikuti setting tampil/fullscreen yang sama dengan volume, dan tidak
  mengubah C++/D-Bus/config key/identitas upstream.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `README.md`, `FORK.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** `cmake --build build -j$(nproc)` lulus; targeted offscreen `tst_logic.qml`
  **111/111 lulus**, `tst_settings.qml` **18/18 lulus**, `tst_island.qml` **156/156 lulus**;
  CTest penuh lewat
  `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=... ctest --test-dir build --output-on-failure`
  **16/16 lulus**; `git diff --check` bersih. Install ulang setelah stop normal unit autostart
  lalu start: service `active/running` (MainPID 88366), journal `-p warning` kosong, D-Bus
  `io.github.alnyz.DynamicIsland` milik PID 88366, `plasmarc [OSD] Enabled=false`,
  `plasma-state.json` mode `600`.

---

## 2026-12-30 — feat: expand long notification alerts on hover

- **Perubahan:** `qml/logic.js` menambah `notificationLayout(textHeight, hasButtons, maxHeight)`
  dan `alertSize()` kini menerima tinggi notifikasi hasil layout. `qml/AlertView.qml` membungkus
  judul/isi penuh saat hover (`expanded`), menghitung tinggi kartu, menjepitnya ke `maxHeight`,
  dan menampilkan viewport ter-clip (`contentHeight`, `scrollY`, `notificationScrollbar`,
  `WheelHandler`) bila isi melebihi batas; ikon aplikasi tetap di atas pada kartu tinggi dan
  divider/tombol aksi tetap di bawah tanpa tertimpa. `qml/Island.qml` meneruskan
  `alertView.notificationHeight` ke `alertSize()`, mengikat `expanded` ke `hovered`, menghitung
  `maxAlertHeight = parent.height - y - 8`, mencegah wheel menggulir teks ikut mengubah volume,
  dan menahan timer `openOnHover` selama `mode === "alert"`. Test regresi baru di
  `tests/tst_logic.qml` dan `tests/tst_island.qml` mencakup notifikasi panjang tanpa/dengan
  tombol, teks pendek tetap 64/100 px, penjepitan tinggi + scroll + volume tidak berubah, klik
  tombol aksi saat kartu diperluas, dan `openOnHover` yang menunggu notifikasi.
- **Alasan/dampak:** judul/isi notifikasi panjang sebelumnya selalu elide sehingga tidak terbaca
  lengkap; hover kini menampilkan teks lengkap dengan ukuran menyesuaikan tanpa menimpa tombol
  atau keluar kanvas. Perilaku tetap event-driven (tanpa timer/polling baru; `WheelHandler` hanya
  aktif saat hover dan overflow), tidak mengubah C++/D-Bus/config key/identitas upstream, dan
  keluar dari hover mengembalikan elide serta ukuran semula.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `README.md`, `FORK.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** `cmake --build build -j$(nproc)` lulus; CTest penuh lewat
  `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=... ctest --test-dir build --output-on-failure`
  **16/16 lulus** (total 100,04 dtk; `qml` 97,15 dtk); targeted offscreen `tst_logic.qml`
  **110/110 lulus** dan `tst_island.qml` **155/155 lulus** (sebelum penambahan assertion klik
  tombol dan tweak posisi ikon, keduanya ikut teruji di `qml` CTest final); `git diff --check`
  bersih. Install ulang setelah stop normal unit autostart lalu start: service `active/running`
  (MainPID 250332), journal `-p warning` kosong, D-Bus `io.github.alnyz.DynamicIsland` milik PID
  250332, `plasmarc [OSD] Enabled=false`, `plasma-state.json` mode `600`.

---

## 2026-12-30 — fix: truthful Bluetooth and microphone/camera alerts

- **Perubahan:** `BluetoothWatcher` kini membaca ulang properti `Connected` aktual dari `GetAll`
  BlueZ saat melaporkan perubahan koneksi (tidak lagi memakai bool `PropertiesChanged` yang bisa
  basi), memakai token per path untuk membatalkan laporan yang didahului perubahan lebih baru,
  dan menjadikan perangkat yang sudah terhubung saat startup sebagai baseline tanpa alert.
  Kegagalan aksi connect/pair/disconnect (termasuk adapter tidak ada/mati dan detail di dalam
  `org.bluez.Error.Failed`) dipancarkan lewat sinyal baru `deviceActionFailed` dengan
  `status: "failed"`, `connected: false`, dan pesan error yang dipetakan; sukses hanya
  diumumkan setelah `Connected` benar-benar `true`. `qml/AlertView.qml` merender state perangkat
  eksplisit (`Connected`/`Disconnected`/`Failed`): kegagalan memakai badge `error-symbolic`,
  pesan error, dan tidak pernah menampilkan ceklis; `qml/Main.qml` mengantrikan alert perangkat
  lewat `queueAlert` (4000 ms, gagal 5000 ms), dan job gagal kini ikut menghormati DND.
  Alert privasi kini mencakup mikrofon/kamera menyala dan berhenti (`L.goneApps`,
  `L.privacyChanges` di `qml/logic.js` → `on: true/false`) dengan ikon serta teks
  `is using`/`stopped using`; label pengaturan diperjelas. Test regresi baru ditambahkan di
  `tests/tst_logic.qml`, `tests/tst_island.qml`, dan `tests/cpp/tst_watchers.cpp`.
- **Alasan/dampak:** sebelumnya alert Bluetooth bisa menampilkan ceklis sukses palsu saat
  koneksi gagal/terputus karena memakai bool lama, dan kegagalan aksi hanya muncul di popup
  tanpa alert; aplikasi yang berhenti memakai mikrofon/kamera juga tidak diberi notifikasi.
  Perubahan ini membuat alert mencerminkan state BlueZ sebenarnya, tidak ada polling/timer
  permanen baru (hanya timer satu-shot yang sudah ada), dan mempertahankan API lama
  (`describe`/`connected` tetap kompatibel untuk alert lama). Tidak ada perubahan config key,
  default, identitas upstream, atau data pengguna.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `README.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** `cmake --build build -j$(nproc)` lulus; CTest penuh lewat
  `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=... ctest --test-dir build --output-on-failure`
  **16/16 lulus** (total 118,29 dtk); targeted offscreen `tst_logic.qml` **109/109 lulus** dan
  `tst_island.qml` **150/150 lulus**; sebelum implementasi test regresi baru gagal pada kode
  lama; `git diff --check` bersih. Install ulang setelah stop normal unit autostart lalu start:
  service `active/running` (MainPID 234104), journal `-p warning` kosong, D-Bus
  `io.github.alnyz.DynamicIsland` milik PID 234104, `plasmarc [OSD] Enabled=false`,
  `plasma-state.json` mode `600`.

---

## 2026-12-28 — feat: redesign notification alerts and history

- **Perubahan:** `qml/AlertView.qml` merancang ulang alert `notification` dalam ukuran tetap
  400 × 64 / 400 × 100: tile ikon aplikasi 38 px ber-radius 11 dengan tint dan border halus,
  baris nama aplikasi (`notificationApp`, objectName baru) + `now`, judul (`alertTitle`) dan
  isi (`alertBody`, objectName baru), penanda urgensi merah (`notificationUrgencyDot`) dan
  border merah saat `urgency >= 2`, divider (`notificationDivider`), serta tombol aksi pill
  28 px (`notificationButtons`/`notificationButtonN`) yang sejajar kolom teks.
  `qml/NotificationsTab.qml` kini memakai header dengan judul lebih besar, badge `notifHeader`
  berwarna amber untuk item baru / netral untuk `all seen`, tombol pill `notifClear` setinggi
  30 px dengan ikon `edit-clear-all-symbolic`, kartu aplikasi dua kolom ber-radius 18 dengan
  tile ikon 28 px/name/badge jumlah, baris 54 px ber-hover dengan tombol hapus 22 px
  (`notifRemove`) saat hover, dan empty state `notifEmpty` dengan bubble ikon + subtitle.
  Warna amber memakai `newColor` (`#ffb340` gelap, `#9a5b00` terang) agar kontras di kedua
  tema. Semua sinyal (`openRequested`/`removeRequested`/`clearRequested`) dan objectName
  yang diuji test lama dipertahankan. Test QML baru:
  `test_notification_shows_app_and_urgency` di `tests/tst_island.qml` dan
  `test_clear_button_affordance` di `tests/tst_notificationstab.qml`.
- **Alasan/dampak:** alert notifikasi sebelumnya hanya ikon kecil + teks tanpa identitas
  aplikasi yang jelas, dan tab riwayat padat dengan tombol Clear all kecil serta pemisah kartu
  yang lemah. Tampilan baru memperjelas hierarki aplikasi/urgensi dan membuat aksi riwayat
  lebih mudah ditemukan tanpa mengubah ukuran alert, perilaku klik/aksi, sinyal, skema data,
  C++/D-Bus, config, atau identitas upstream. Tidak ada install/restart unit live atau
  perubahan config/data pengguna pada iterasi ini.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `README.md`, `FORK.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** `cmake --build build -j$(nproc)` lulus; CTest lewat
  `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=... ctest --test-dir build --output-on-failure`
  **16/16 lulus** (qml 107,07 dtk, total 110,15 dtk); targeted offscreen
  `tst_notificationstab.qml` **9/9 lulus** (403 ms) dan `tst_island.qml` **150/150 lulus**
  (74,82 dtk); preview offscreen terang/gelap dirender untuk pemeriksaan visual. Tidak ada uji
  live di sesi KDE/Plasma nyata.

---

## 2026-12-23 — fix: drive the idle glance and panel clock from an event-loop timer

- **Perubahan:** singleton C++/QML baru `WallClock` (`src/wallclock.{h,cpp}`, terdaftar di
  `qt_add_qml_module` dan `tst_systemstatus`) memakai `QTimer` event loop 15 detik
  (`Qt::CoarseTimer`) dengan properti `active`; timer hanya hidup saat glance idle terlihat atau
  panel terbuka, berhenti saat tersembunyi/tucked/idle animation, memancarkan `tick()` segera
  saat menjadi aktif atau `resync()`, dan melakukan `resync()` saat aplikasi kembali aktif atau
  `Main.qml` memetakan ulang layar. `qml/Island.qml` menerima `wallClock` lewat injeksi (test
  memakai fake), melepas `Timer` glance QML, me-refresh glance saat kembali ke mode `idle`, dan
  meneruskan `tick()` ke `HomePanel.refreshClock()`; `qml/HomePanel.qml` melepas `Timer` 10 detik
  sendiri. `qml/Main.qml` mengikat `Island.wallClock: WallClock` dan memanggil
  `WallClock.resync()` setelah `Screens.apply`. Test baru: QML
  `test_idle_glance_follows_wall_clock`, `test_returning_to_idle_refreshes_glance`,
  `test_wall_clock_active_only_while_needed`, `test_panel_clock_follows_wall_clock`; C++
  `testWallClockResyncAndActivation`, `testWallClockTicksOnlyWhileActive`.
- **Alasan/dampak:** `Timer` QML berjalan di atas animation driver; saat render loop/surface
  berhenti sementara (mis. pindah ke placeholder screen atau resume) glance idle bisa tertinggal
  beberapa menit sementara panel yang baru dibuat segar. `QTimer` C++ tetap mengikuti event loop
  utama, sehingga jam idle dan panel tetap akurat; gating tetap membatasi timer ke fitur yang
  terlihat (1 tick/15 detik), bukan polling. Tidak ada perubahan config, data pengguna, D-Bus,
  atau identitas upstream.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** sebelum fix, 3 test QML regresi baru gagal pada kode lama; setelah fix
  `systemd-run --user ... ctest --test-dir build --output-on-failure` **16/16 passed** (qml
  91,47 dtk, total 94,26 dtk) termasuk `testWallClock...`; build RelWithDebInfo dan install ulang
  setelah stop unit autostart, start lagi: service `active/running` (MainPID 255920), journal
  `-p warning` kosong, D-Bus `io.github.alnyz.DynamicIsland` milik PID 255920, `[OSD] Enabled=false`,
  `plasma-state.json` mode `600`; sampel CPU 15 dtk setelah startup 91,48 ms (0,609%).

---

## 2026-12-21 — feat: choose which monitor shows the island

- **Perubahan:** singleton C++/QML baru `Screens` (`src/screens.{h,cpp}`, terdaftar di
  `qt_add_qml_module` dan `tst_watchers`) mendeteksi semua monitor aktif secara event-driven
  (`QGuiApplication::screenAdded/screenRemoved/primaryScreenChanged` dan
  `QScreen::geometryChanged`, digabung lewat `QTimer::singleShot(0)` tanpa polling), mengekspos
  daftar `{ name, model, width, height, primary }` terurut nama konektor, serta
  `resolve()`/`applyToWindow()` untuk memilih monitor tersimpan → primary → monitor pertama.
  `src/main.cpp` tidak lagi mem-pin layar primer saat startup dan menyetel
  `LayerShellQt::Window::setCloseOnDismissed(false)` agar window tetap hidup saat output hilang.
  `qml/Main.qml` menerapkan layar sebelum `show()`, saat `prefs.display.screen` berubah, dan saat
  `Screens.screensChanged`; memindahkan window terlihat dilakukan dengan hide →
  `setScreen()` window + layer → show agar `QWaylandLayerSurface` membuat surface baru di output
  target. `Prefs.qml` menyimpan `display.screen` (`""` = otomatis/primer, default) di grup
  `[display]` dan ikut `reset()`. `SettingsWindow.qml` mendapat halaman **Display** berisi ComboBox
  `monitorPicker` dan label `monitorMissing`; `logic.js` menambah `screenChoices()` dan
  `screenConnected()`. `FullScreenWatcher.screenName` tetap mengikuti `root.screen.name` sehingga
  watcher fullscreen mengikuti monitor terpilih. Test C++ (`screenResolution`, `screenDescription`,
  `screensListsCurrentMonitors`, `screenApplicationFallback`) dan QML (`tst_prefs`, `tst_logic`,
  `tst_settings`) ditambahkan/diperbarui.
- **Alasan/dampak:** pengguna bisa memilih monitor mana yang menampilkan island lewat
  **Settings → Display**, dengan default **Primary display (automatic)** yang mempertahankan
  perilaku layar primer Qt sebelumnya. Monitor terdeteksi otomatis saat hotplug; pilihan yang
  monitornya dicabut kembali ke layar primer tanpa menghapus preferensi dan pulih saat monitor
  tersambung lagi. Tidak ada polling/timer berkala, tidak ada data baru di luar preferensi
  `[display] screen` di config yang sudah ada, dan identitas upstream tidak berubah.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `README.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** probe `WAYLAND_DEBUG=1` di sesi Wayland nyata membuktikan hide → `setScreen` →
  show mengirim `get_layer_surface` baru ke `wl_output` berbeda; probe `kwin_wayland --virtual`
  menjalankan binary terpasang dengan preferensi monitor terhubung, monitor tidak terhubung
  (fallback), dan otomatis tanpa QML warning/binding loop dan mempertahankan `[display] screen`.
  QML offscreen `tst_settings` 18/18; CTest penuh lewat `systemd-run --user ... ctest --test-dir
  build --output-on-failure`: **16/16 passed** (qml 90,09 dtk, total 92,67 dtk). Build +
  install/restart normal (stop unit autostart, `cmake --install build`, start): service
  `active/running` (MainPID 165887), journal tanpa warning sejak start, D-Bus
  `io.github.alnyz.DynamicIsland` dimiliki PID 165887, `plasmarc [OSD] Enabled=false`, folder data
  `700` dan `plasma-state.json` mode `600`. Catatan: di sesi ini `QGuiApplication::primaryScreen()`
  melaporkan `HDMI-A-1` sedangkan primary KDE/kscreen adalah `eDP-1`; mode otomatis mengikuti
  layar primer Qt, dan memilih monitor di Settings mem-pin konektor tersebut.

---

## 2026-12-18 — fix: power Bluetooth on past rfkill and theme the quick popups

- **Perubahan:** `SystemStatus::setBluetooth(true)` sekarang menjalankan
  `rfkill unblock bluetooth` sebelum `bluetoothctl power on`; BlueZ menolak `power on` dengan
  `org.bluez.Error.Blocked` selama adapter di-soft-block (mis. setelah dimatikan dari Plasma).
  `SystemStatus::run()` menyelesaikan proses berantai tepat sekali dan tetap melanjutkan langkah
  berikutnya bila `rfkill` tidak terpasang. `QuickButtons.qml` meneruskan `palette: quick.palette`
  ke `WifiPopup` dan `BluetoothDevices`; karena popup hidup di window overlay di luar pohon item
  `Island`, palette tidak diwarisi, dan sekarang background/border/teks/hover/accent popup
  mengikuti tema gelap/terang, custom colour, dan accent Island, termasuk saat tema diubah
  selagi popup terbuka.
- **Alasan/dampak:** toggle Bluetooth di popup kembali berfungsi untuk adapter yang soft-blocked,
  dan popup Wi-Fi/Bluetooth tidak lagi tampil dengan palette Qt terang default di island gelap.
  Tidak ada data tambahan yang dikirim atau file pengguna yang diubah.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `README.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** test C++ `testBluetoothPowerLiftsRfkillBlock` gagal tanpa fix (hanya
  `bluetoothctl power on` tercatat) dan lulus setelahnya dengan urutan `rfkill unblock bluetooth`
  → `bluetoothctl power on`, state powered berubah, dan `bluetoothctl show` dipanggil ulang. Test
  QML `test_quick_popups_follow_island_palette` gagal tanpa fix (`#efefef` vs `#000000`) dan
  lulus setelahnya untuk kedua popup, termasuk perubahan custom colour dan light theme saat
  popup terbuka. QML offscreen: `tst_island` 145/145, `tst_quickbuttons` 6/6, `tst_wifipopup`
  9/9, `tst_btdevices` 10/10. CTest penuh lewat `systemd-run --user ... ctest --test-dir build
  --output-on-failure`: **16/16 passed** (total 89,98 dtk). Build + install ulang normal (stop
  unit autostart, `cmake --install build`, start): service `active/running` (MainPID 271681),
  journal tanpa warning, D-Bus `io.github.alnyz.DynamicIsland` dimiliki proses baru, `plasmarc
  [OSD] Enabled=false`, `plasma-state.json` mode `600`. State Bluetooth dikembalikan ke kondisi
  awal (soft-blocked, powered off) agar pengguna bisa menguji toggle dari popup.

---

## 2026-12-18 — fix: keep panel open while hovering Wi-Fi and Bluetooth popups

- **Perubahan:** `QQC.Popup` Wi-Fi/Bluetooth dirender di window overlay di luar pohon item
  `Island`, sehingga `HoverHandler` akar `Island` kehilangan hover saat kursor masuk popup dan
  `closeTimer` 600 ms menutup panel. `WifiPopup`/`BluetoothDevices` sekarang mengekspos
  `popupHovered` dari `HoverHandler` pada `contentItem` dengan `margin: popup.padding` supaya
  seluruh area popup terhitung; nilainya diteruskan lewat `QuickButtons.popupHovered` →
  `HomePanel.quickPopupHovered` → `Island.hovered = hover.hovered || quickPopupHovered`. Hover
  popup ikut bersih saat popup ditutup/dihancurkan sehingga panel tetap bisa menutup normal.
- **Alasan/dampak:** popup daftar Wi-Fi/Bluetooth tetap terbuka saat pengguna menggerakkan kursor
  ke atau berinteraksi di dalam popup; panel baru menutup setelah kursor meninggalkan area
  island/popup atau lewat Escape/klik di luar/tutup normal. Input region, keyboard, dan ukuran
  kanvas tidak berubah. Tiga test regresi ditambahkan di `tests/tst_island.qml` (hover popup
  Wi-Fi/Bluetooth melewati batas `closeTimer`, dan hover popup dibersihkan saat popup ditutup).
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `README.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** QML offscreen `tst_island` 144/144, `tst_quickbuttons` 6/6, `tst_wifipopup` 9/9,
  `tst_btdevices` 10/10. Tanpa patch, dua test hover popup gagal karena `island.open` menjadi
  `false` setelah 600 ms dan test reset gagal karena hook hover belum ada. CTest penuh lewat
  `systemd-run --user ... ctest --test-dir build --output-on-failure` **16/16 passed** (qml 88.56
  dtk, total 91.13 dtk). Build ulang sukses; install/restart normal (stop unit autostart,
  `cmake --install build`, start lagi): service `active/running`, journal tanpa warning, D-Bus
  `io.github.alnyz.DynamicIsland` dimiliki proses baru (MainPID 250159), `plasmarc [OSD]
  Enabled=false`, `plasma-state.json` mode `600`.

---

## 2026-12-18 — feat: add Wi-Fi and Bluetooth device lists to quick buttons

- **Perubahan:** klik kiri tombol cepat Wi-Fi/Bluetooth sekarang membuka popup daftar perangkat
  bergaya island; klik kanan tetap menyalakan/mematikan radio. `src/wifinetworks.{h,cpp}` baru
  memakai D-Bus sistem NetworkManager langsung (daftar jaringan, scan hanya saat popup terbuka,
  connect/disconnect, profil tersimpan, radio, helper keamanan/error) tanpa `nmcli` dan tanpa
  password di argumen proses. `BluetoothWatcher` diperluas dengan `allDevices`
  (connected/paired/discovered + battery/RSSI), status adapter, discovery hanya saat popup aktif
  (timer 15 detik), power/scan, connect/disconnect via D-Bus BlueZ, pairing
  `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>` dengan MAC tervalidasi.
  `qml/WifiPopup.qml` dan `qml/BluetoothDevices.qml` menampilkan daftar, kontrol radio/refresh,
  aksi, error terbatas 4 baris, list maks 220 px, dan prompt password Wi-Fi yang meminta keyboard
  Island lalu dibuang saat ditutup. Wiring `QuickButtons`/`HomePanel`/`Island`/`Main.qml` membuat
  tinggi panel mengikuti popup di tab mana pun tanpa keluar kanvas `900×460`.
- **Alasan/dampak:** pengguna dapat memilih jaringan dan perangkat Bluetooth langsung dari island
  dengan alur yang konsisten; data D-Bus hanya disubscribe/di-scan saat popup terlihat sehingga
  tetap event-driven dan hemat. Password hanya dikirim ke NetworkManager lewat secret D-Bus.
- **Dokumen diperbarui:** `docs/ARCHITECTURE.md`, `FORK.md`, `README.md`, `AGENTS.md`,
  `docs/INDEX.md`, `docs/AI_WORKFLOW.md`, `docs/CHANGELOG.md`.
- **Verifikasi:** `cmake --build build -j"$(nproc)"` sukses; QML offscreen `tst_island` 141/141
  (termasuk tinggi popup quick dalam kanvas), `tst_wifipopup` 9/9, `tst_quickbuttons` 6/6,
  `tst_btdevices` 10/10 (termasuk init/cleanup); `tst_wifinetworks` lulus via
  `dbus-run-session`; CTest penuh lewat `systemd-run --user ... ctest --test-dir build
  --output-on-failure` **16/16 passed** (qml 78.9 dtk, total 81.4 dtk). Install/restart normal:
  stop unit autostart, `cmake --install build`, start lagi; service `active/running`, journal
  tanpa warning, D-Bus `io.github.alnyz.DynamicIsland` dimiliki proses baru, `plasmarc [OSD]
  Enabled=false`, `plasma-state.json` mode `600`. Batasan hardware: tidak ada adapter Wi-Fi
  (`wlan0`) dan adapter Bluetooth biasanya powered off, jadi scan/connect/pair live tidak diuji
  di perangkat nyata.

---

## 2026-12-18 — docs: rewrite README for the fork and add fork copyright notice

- **Perubahan:** `README.md` ditulis ulang sebagai dokumentasi pengguna fork
  `ReyyIchiro/plasma-dynamic-island`: pemberitahuan fork di awal dan kredit/lisensi di akhir,
  identitas aplikasi yang dipertahankan, daftar perubahan fork, requirement/build/test/install,
  pemulihan Plasma (`--restore-plasma`), fitur, setting, layanan jaringan & privasi, lokasi data,
  dan tautan dokumen maintainer. `LICENSE` mempertahankan baris asli `Copyright (c) 2026 Alnyz`
  dan menambahkan `Copyright (c) 2026 ReyyIchiro (fork modifications)`. Referensi README di
  `AGENTS.md`, `docs/INDEX.md`, `docs/AI_WORKFLOW.md`, dan `FORK.md` disesuaikan.
- **Alasan/dampak:** README kini menjelaskan repo fork secara utuh atas nama maintainer fork tanpa
  menghapus atribusi upstream atau melanggar MIT; tidak ada perubahan kode runtime.
- **Dokumen diperbarui:** `README.md`, `LICENSE`, `AGENTS.md`, `docs/INDEX.md`,
  `docs/AI_WORKFLOW.md`, `docs/CHANGELOG.md`, `FORK.md`.
- **Verifikasi:** link/path internal divalidasi; fakta fitur, setting, endpoint jaringan,
  permission, dan batasan full-screen dicocokkan dengan source; `git diff --check`; docs/lisensi
  saja sehingga test runtime tidak dijalankan ulang.

---

## 2026-12-18 — docs: add AI contributor and architecture guide

- **Perubahan:** menambahkan panduan kontributor AI (`AGENTS.md`), peta dokumentasi
  (`docs/INDEX.md`), arsitektur lengkap (`docs/ARCHITECTURE.md`), alur kerja/playbook AI
  (`docs/AI_WORKFLOW.md`), changelog ini, serta pointer untuk AI tool lain (`CLAUDE.md`,
  `GEMINI.md`, `.github/copilot-instructions.md`) dan tautan dari `FORK.md`.
- **Alasan/dampak:** setiap agent berikutnya wajib membaca aturan/arsitektur sebelum mengubah
  kode, melakukan riset lebih dulu, mematuhi batas keamanan/performa/integrasi, dan
  mendokumentasikan setiap update. Tidak ada perubahan kode runtime.
- **Dokumen diperbarui:** `AGENTS.md`, `docs/INDEX.md`, `docs/ARCHITECTURE.md`,
  `docs/AI_WORKFLOW.md`, `docs/CHANGELOG.md`, `FORK.md`, pointer AI.
- **Verifikasi:** dokumentasi dicocokkan dengan source/test (jumlah test QML 22 file, CTest
  15 test, path/permission, ukuran/durasi alert, watcher/timer); `git diff --check` (lihat
  laporan commit).

---

## 2026-12-18 — feat: mirror Plasma power profile changes in the island (`02e51c2`)

- **Perubahan:** `PowerProfileWatcher` (libdbus monitor read-only) memantau
  `org.kde.osdService.powerProfileChanged` ke `org.kde.plasmashell`; alert `profile` kompak
  300×`barHeight` (2200 ms) dengan mapping `power-saver`/`balanced`/`performance` di
  `qml/logic.js`; gating `prefs.show.levels`, `fullScreen.levels`, `!island.open`; alert
  `profile` masuk daftar level-style yang dibuang saat alert adzan aktif.
- **Alasan/dampak:** OSD power profile Plasma ikut tersembunyi saat island menggantikan OSD;
  permintaan dari shortcut `Meta+B`/applet baterai kini tercermin di island. Perubahan dari
  `powerprofilesctl set ...` tetap tidak dimirror karena tidak meminta OSD.
- **Dokumen diperbarui:** `FORK.md`, `README.md` (bila menyebut fitur), dokumentasi kode/test.
- **Verifikasi:** CTest penuh **15/15 lulus** via `systemd-run --user ... ctest --test-dir build
  --output-on-failure`; install ulang dan restart unit autostart; journal bersih; uji live
  watcher menerima `power-saver`, profil dikembalikan ke `performance`; `[OSD] Enabled=false`
  dan `plasma-state.json` mode `600`.

---

## 2026-12-18 — docs: record the systemd autostart unit and stop commands (`ec26ec2`)

- **Perubahan:** mencatat nama unit generated `app-dynamic\x2disland@autostart.service`, cara
  stop/start yang aman (termasuk quoting backslash), dan verifikasi autostart di `FORK.md`.
- **Alasan/dampak:** mencegah salah ketik unit atau `kill -9` yang melewati restore Plasma.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** docs-only; unit/status dicek di sesi pengguna.

---

## 2026-12-17 — docs: record the GitHub fork and primary display fix (`db48851`)

- **Perubahan:** menambahkan dokumentasi repo GitHub fork, remote `origin`/`upstream`, aturan
  push hanya ke fork sendiri, dan perubahan pemasangan layar utama di `FORK.md`.
- **Alasan/dampak:** menjaga fork tetap sinkron dengan upstream tanpa mendorong ke
  `Alnyz/dynamic-island`.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** docs-only; remote dan riwayat git dicek.

---

## 2026-12-17 — fix: show the island on the primary display (`f582ad1`)

- **Perubahan:** `src/main.cpp` memasang `window->setScreen(primary)` dan
  `layer->setScreen(primary)` untuk `QGuiApplication::primaryScreen()` (di laptop ini `eDP-1`).
- **Alasan/dampak:** Qt memilih layar berdasarkan koordinat (0,0) yang pada multi-monitor bisa
  monitor eksternal di atas laptop, bukan layar utama KDE; island kini selalu tampil di layar
  utama dan watcher fullscreen mengikuti layar tersebut.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** build ulang, install, restart autostart, cek window/permukaan LayerShell di
  layar primer (tanpa input asli).

---

## 2026-12-17 — docs: document the local fork, recovery and upstream sync (`dc44ecc`)

- **Perubahan:** menambahkan `FORK.md` yang merangkum perubahan fork, build/install/autostart,
  keamanan/privasi, pemulihan Plasma, sinkronisasi upstream, uninstall, dan troubleshooting.
- **Alasan/dampak:** memberikan acuan operasional tunggal untuk fork.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** docs-only.

---

## 2026-12-17 — fix: keep private data private and quote autostart exec (`644e9d7`)

- **Perubahan:** `NotesStore`, `TodoStore`, `NotificationLog`, dan `ClipboardHistory` memakai
  folder `0700`/file `0600` + tulis atomik `QSaveFile` serta merapikan permission file lama;
  `AppConfig` membuat `dynamic-island.conf` dengan mode `0600`, menulis autostart atomik, dan
  meng-quote path `Exec=` sesuai aturan Desktop Entry/KConfig.
- **Alasan/dampak:** data pribadi (catatan, clipboard, To-Do, riwayat notifikasi, URL iCal)
  tidak terbaca pengguna lain; autostart aman untuk path dengan karakter khusus.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** test permission/quoting (`tst_notes`, `tst_todo`, `tst_history`,
  `tst_clipboard`, `tst_appconfig`).

---

## 2026-12-17 — fix: keep one instance and restore plasma settings safely (`97089e5`)

- **Perubahan:** `InstanceGuard` (lock single instance di runtime dir) mencegah dua island;
  `PlasmaSettings` snapshot OSD/popup Plasma ke `plasma-state.json` (privat, atomik) sebelum
  mengubah dan memulihkannya saat exit/sinyal/crash berikutnya, dengan `--restore-plasma`;
  pengguna yang sudah mematikan OSD/popup tidak diambil alih; handler sinyal mengubah
  SIGTERM/SIGINT/SIGHUP/SIGQUIT menjadi quit normal.
- **Alasan/dampak:** mencegah dua instance berebut config/KWin dan memastikan setting Plasma
  pengguna tidak hilang saat island berhenti/berpindah.
- **Dokumen diperbarui:** `FORK.md`.
- **Verifikasi:** `tst_instanceguard`, `tst_watchers` (PlasmaSettings), test penuh 15/15, uji
  siklus stop/start dan crash recovery.
