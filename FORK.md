# Catatan fork: `plasma-dynamic-island`

Repo ini adalah fork dari [Alnyz/dynamic-island](https://github.com/Alnyz/dynamic-island)
(MIT) untuk laptop CachyOS + KDE Plasma 6 Wayland. Fork ini disimpan di
[ReyyIchiro/plasma-dynamic-island](https://github.com/ReyyIchiro/plasma-dynamic-island).
Nama repo adalah `plasma-dynamic-island`, tetapi **identitas aplikasi sengaja tetap memakai
nama upstream** (`dynamic-island`) supaya sinkronisasi upstream tetap mudah dan semua path,
shortcut, D-Bus, serta pengaturan Plasma yang sudah ada tetap cocok.

- Remote git: `origin` → `https://github.com/ReyyIchiro/plasma-dynamic-island.git`,
  `upstream` → `https://github.com/Alnyz/dynamic-island.git`.
- Branch kerja: `main` (di atas commit upstream `9f8ac77`, ditambah commit lokal fork ini;
  `main` melacak `origin/main`).
- **Panduan AI wajib**: [`AGENTS.md`](AGENTS.md) (kontrak dan aturan keras),
  [`docs/INDEX.md`](docs/INDEX.md) (peta dokumen), [`docs/AI_WORKFLOW.md`](docs/AI_WORKFLOW.md)
  (prosedur riset-first, playbook, verifikasi), [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
  (arsitektur runtime), dan [`docs/CHANGELOG.md`](docs/CHANGELOG.md) (wajib diisi setiap
  update). Dokumen ini fokus pada operasional dan sejarah fork.

## 1. Apa yang dilakukan upstream

Dynamic Island adalah panel/notch di atas layar untuk KDE Plasma 6 Wayland:

- **Arsitektur**: executable C++17 Qt 6.8+ dengan modul QML `Island` (resource QML tertanam
  di binary), LayerShellQt (`scope=dock`, `LayerTop`, `ExclusiveZone=-1`), KF6
  (Config, GlobalAccel, IdleTime, WindowSystem, CalendarCore, GuiAddons), dan helper C++
  kecil sebagai tipe QML.
- **Integrasi KDE**:
  - KWin script `dynamic-island-fullscreen` (disalin ke cache dari `data/kwin/fullscreen.js`)
    melaporkan jendela full-screen lewat D-Bus `io.github.alnyz.DynamicIsland` `/FullScreen`,
    dan menjaga island tetap di atas panel dock lain.
  - `WindowActivator` menjalankan KWin script sekali pakai untuk membawa jendela aplikasi ke
    depan, atau memanggil `gtk-launch <desktop-entry>` bila jendela belum ada.
  - Shortcut global didaftarkan lewat KGlobalAccel dengan desktop file name `dynamic-island`:
    `Meta+N` (buka/tutup panel) dan `Meta+Shift+V` (clipboard history).
  - Saat fitur level/notifikasi aktif, upstream menonaktifkan OSD Plasma (`plasmarc [OSD]
    Enabled=false`) dan popup notifikasi Plasma per aplikasi (`plasmanotifyrc
    [Applications][*] ShowPopups=false`) agar alert island menggantikannya.
- **Fitur**: pemutar musik MPRIS + lirik + cover, timer/Pomodoro, mixer volume, notifikasi
  dan riwayatnya, clipboard history, catatan, To-Do, kalender/ICS, cuaca (Open-Meteo),
  jadwal salat, berita gempa BMKG, Bluetooth, battery, backlight, Caps/Num Lock, mute/unmute
  mikrofon, update `checkupdates`, dan jam tangan sistem.
- **Data lokal**:
  - `~/.config/dynamic-island.conf` — pengaturan QML, termasuk URL iCal rahasia.
  - `~/.local/share/dynamic-island/clipboard/` — `history.json` + PNG gambar clipboard.
  - `~/.local/share/dynamic-island/notes/` — satu file `.txt` per catatan.
  - `~/.local/share/dynamic-island/todo.json`
  - `~/.local/share/dynamic-island/notifications.json`
- **Jaringan** (fitur bisa dimatikan di Settings; lihat juga README upstream):
  Open-Meteo, geojs.io, BigDataCloud, Google Calendar/iCal, BetterLyrics
  (`lyrics-api.boidu.dev`) / QQ Music, lrc.red, LRCLIB, iTunes Search API, BMKG. Ada satu
  endpoint HTTP polos `http://ping.archlinux.org/nm-check.txt` untuk cek internet
  (hanya membaca teks balasan, bukan data pribadi).
- **Proses eksternal**: `wpctl`, `nmcli`, `bluetoothctl`, `spectacle`, `loginctl`,
  `gtk-launch`, `checkupdates`, `paru`/`yay`/`sudo pacman`, `konsole`, `filelight`,
  `pw-play`, `plasma-systemmonitor`.

## 2. Perubahan pada fork ini

Semua perubahan lokal ditulis dalam commit terpisah di atas upstream. Ringkasnya:

1. **Satu instance saja** (`src/instanceguard.{h,cpp}`, `src/main.cpp`)
   - Memakai `QLockFile` di `XDG_RUNTIME_DIR/dynamic-island.lock`.
   - Instance kedua keluar dengan pesan, tidak menggambar island kedua atau berebut config.
   - Lock basi dari proses yang mati dibersihkan otomatis oleh Qt.
2. **Snapshot/restore pengaturan Plasma yang aman** (`src/plasmasettings.{h,cpp}`,
   `src/main.cpp`, `qml/Main.qml`)
   - Sebelum mengubah OSD/popup Plasma, nilai asli tiap key dicatat ke
     `~/.local/share/dynamic-island/plasma-state.json` (0600, folder 0700).
   - Aplikasi yang memang sudah dimatikan pengguna (`ShowPopups=false` atau OSD sudah
     `Enabled=false`) tidak diambil alih/diubah.
   - Saat keluar normal, `aboutToQuit` mengembalikan nilai persis seperti semula: key yang
     tadinya tidak ada dihapus, key eksplisit dikembalikan nilainya, dan grup aplikasi baru
     yang dibuat untuk popup dihapus.
   - `SIGTERM`/`SIGINT`/`SIGHUP`/`SIGQUIT` diubah menjadi quit normal lewat self-pipe + Qt,
     sehingga logout/`systemctl --user stop` tetap memulihkan Plasma.
   - Jika proses dibunuh paksa (`SIGKILL`) atau crash, file recovery tetap ada; peluncuran
     berikutnya memulihkan dulu state lama sebelum menerapkan fitur lagi. Bisa juga dipulihkan
     manual tanpa display: `~/.local/bin/dynamic-island --restore-plasma` (menolak jika island
     masih berjalan; hentikan dulu).
   - `WriteConfigFlags::Notify` + `KConfig::syncNow()` tetap dipakai agar Plasma langsung
     menerima perubahan.
3. **Privasi file data** (`src/notesstore.cpp`, `src/todostore.cpp`,
   `src/notificationlog.cpp`, `src/clipboardhistory.cpp`)
   - Folder data baru `0700`, file data `0600` (catatan, To-Do, riwayat notifikasi,
     clipboard `history.json`/gambar). Folder bersama `dynamic-island` dirapatkan ke `0700`.
   - Penulisan catatan, To-Do, notifikasi, dan clipboard memakai `QSaveFile` (atomik).
   - File lama yang dibuat versi upstream ikut dirapatkan saat dibaca.
4. **Autostart lebih aman** (`src/appconfig.cpp`)
   - Path executable di `Exec=` dikutip sesuai aturan Desktop Entry (termasuk escape `"`, `\`,
     `` ` ``, `$`, dan `%`), ditulis atomik lewat `QSaveFile`.
5. **Pilihan monitor, default layar primer** (`src/screens.{h,cpp}`, `src/main.cpp`,
   `qml/Main.qml`, `qml/Prefs.qml`, `qml/SettingsWindow.qml`, `qml/logic.js`)
   - Qt memilih layar berdasarkan posisi (0, 0), yang di setup multi-monitor bisa monitor
     eksternal di atas laptop. Window QML dan permukaan LayerShellQt dipasang eksplisit ke
     `QGuiApplication::primaryScreen()` secara default (perilaku yang sama seperti perbaikan
     sebelumnya), dan tidak lagi bergantung pada koordinat default Qt.
   - Singleton `Screens` mendeteksi semua monitor aktif secara dinamis (`screenAdded`,
     `screenRemoved`, `primaryScreenChanged`, `geometryChanged`, digabung lewat refresh satu
     event-loop tick tanpa polling) dan mengekspos daftar `{ name, model, width, height, primary }`
     yang diurutkan berdasarkan nama konektor. `Screens.resolve()` memilih monitor tersimpan bila
     masih terhubung, kalau tidak kembali ke layar primer, lalu monitor pertama.
   - **Settings → Display** menampilkan ComboBox berisi opsi **Primary display (automatic)**
     (`screen: ""`) dan setiap monitor terhubung; pilihan disimpan di `[display] screen`
     `~/.config/dynamic-island.conf`, ikut di-reset, dan tidak hilang saat monitor diputus-pasang.
     Jika monitor pilihan sedang tidak terhubung, halaman menampilkan keterangan fallback ke layar
     primer. `Main.qml` menerapkan ulang pilihan saat preferensi berubah atau daftar monitor
     berubah, sehingga fallback dan pemulihan otomatis berjalan.
   - Layer-shell memilih output hanya saat surface dibuat; `Screens.applyToWindow()` melakukan
     no-op bila window dan layer sudah di layar target, atau hide → `setScreen()` keduanya →
     show untuk membuat surface baru saat berpindah monitor. `layer->setCloseOnDismissed(false)`
     menjaga window tetap hidup saat compositor menutup surface karena output hilang.
     `FullScreenWatcher.screenName` tetap mengikuti `root.screen.name`, jadi watcher fullscreen
     otomatis mengikuti monitor terpilih.
   - Catatan mesin ini (probe 2026-12-21): `QGuiApplication::primaryScreen()` melaporkan
     `HDMI-A-1` (0,0) sedangkan primary KDE/kscreen (priority 1) adalah `eDP-1` (0,1080). Karena
     itu UI menyebut opsi otomatis sebagai layar primer Qt, bukan primary KDE; memilih monitor
     tertentu dengan nama konektor mem-pin island ke sana.
6. **Alert power profile Plasma di notch** (`src/powerprofilewatcher.{h,cpp}`, `qml/Main.qml`,
   `qml/AlertView.qml`, `qml/logic.js`)
   - Plasma menampilkan OSD saat profil daya diganti lewat shortcut `Meta+B` atau applet
     baterai. Karena island menggantikan OSD Plasma (`Show → Volume, brightness, microphone mute
     and power profile`), OSD itu ikut tersembunyi.
   - `PowerProfileWatcher` memantau read-only panggilan D-Bus
     `org.kde.osdService.powerProfileChanged` ke `org.kde.plasmashell` lewat koneksi monitor
     libdbus terpisah (tidak pernah mengirim pesan atau mengubah profil). Permintaan OSD dari
     shortcut/applet diteruskan ke QML sebagai alert `profile` kompak 300×`barHeight` dengan
     ikon dan warna mengikuti tema island: Power Saver (hijau), Balanced (biru), Performance
     (oranye).
   - Alert mengikuti pengaturan `Show → Volume, brightness, microphone mute and power profile`
     dan `Over full-screen apps → Volume, brightness, microphone mute and power profile`. Jika
     OSD Plasma dikembalikan (`Show` dimatikan), alert island tidak ditampilkan agar tidak dobel; OSD
     Plasma yang muncul. Perubahan profil dari skrip (`powerprofilesctl set ...`) memang tidak
     meminta OSD, jadi tidak ditampilkan oleh island. Jika koneksi monitor gagal atau Plasma
     mengubah panggilan OSD-nya, watcher hanya berhenti diam-diam tanpa mengganggu island.
7. **Daftar Wi-Fi dan Bluetooth dari tombol cepat** (`src/wifinetworks.{h,cpp}`,
   `src/bluetoothwatcher.{h,cpp}`, `qml/WifiPopup.qml`, `qml/BluetoothDevices.qml`,
   `qml/QuickButtons.qml`, `qml/HomePanel.qml`, `qml/Island.qml`, `qml/Main.qml`)
   - Klik kiri tombol Wi-Fi/Bluetooth membuka popup daftar perangkat bergaya island; klik kanan
     tetap menyalakan/mematikan radio. Header popup punya toggle radio dan refresh/scan.
   - Wi-Fi memakai D-Bus sistem NetworkManager langsung (`WifiNetworks`): daftar jaringan
     terdekat (connected lebih dulu, lalu sinyal terkuat), scan hanya saat popup terbuka,
     connect jaringan baru/profil tersimpan, prompt password inline, disconnect, dan radio.
     Password hanya dikirim ke NetworkManager lewat secret D-Bus; tidak pernah lewat argumen
     proses, shell, log, atau ditulis island ke disk. Profil tersimpan tetap dipakai ulang;
     password baru bisa dimasukkan lagi setelah kegagalan autentikasi.
   - `BluetoothWatcher` kini juga menyediakan daftar connected/paired/discovered (battery/RSSI),
     status adapter `present`/`powered`/`discovering`, discovery hanya saat popup terbuka
     (berhenti otomatis setelah 15 detik), connect/disconnect lewat D-Bus BlueZ, dan pairing
     lewat `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>` dengan MAC tervalidasi
     dan argumen terstruktur. Alert/glance perangkat Bluetooth yang sudah ada tetap bekerja.
   - Popup mengikuti tema island: karena `QQC.Popup` dirender di window overlay di luar pohon
     item `Island`, `QuickButtons.qml` meneruskan `palette: quick.palette` secara eksplisit
     sehingga background, border, teks, hover, dan accent mengikuti tema gelap/terang, custom
     colour, serta accent Island, termasuk saat tema diubah selagi popup terbuka.
   - Toggle Bluetooth di popup/klik kanan menyalakan adapter yang soft-blocked dengan menjalankan
     `rfkill unblock bluetooth` sebelum `bluetoothctl power on`; kegagalan atau ketiadaan
     `rfkill` tidak menghentikan langkah `bluetoothctl`.
   - Popup mengikuti tinggi daftar (maks 220 px) dan error (maks 4 baris) agar tetap di dalam
     kanvas `900×460`; panel ikut tumbuh di tab mana pun, input region tetap mengikuti island,
     dan keyboard Island aktif saat field password Wi-Fi tampil. Password dibuang saat popup
     ditutup. Karena popup dirender di window overlay di luar item tree `Island`, hover popup
     diekspor lewat `popupHovered` dan digabung ke `Island.hovered`; panel tetap terbuka selama
     kursor berada di popup dan baru menutup setelah kursor meninggalkan area island/popup.
8. **Jam glance idle dan panel memakai event-loop timer** (`src/wallclock.{h,cpp}`,
   `qml/Island.qml`, `qml/HomePanel.qml`, `qml/Main.qml`)
   - Sebelumnya glance idle memakai `Timer` QML 15 detik dan panel punya `Timer` QML 10 detik.
     Keduanya mengikuti animation driver Qt Quick; saat surface LayerShell tersembunyi/dipetakan
     ulang (placeholder screen setelah monitor dicabut atau resume) render loop berhenti dan timer
     bisa membeku, sehingga glance menampilkan jam lama (`14:54` saat sudah `14:57`) sementara panel
     yang baru dibuka membuat `new Date()` segar.
   - Singleton C++ `WallClock` memakai `QTimer` event loop utama (15 detik, `Qt::CoarseTimer`) dan
     properti `active`; timer hanya hidup saat glance idle terlihat atau panel terbuka, berhenti
     saat tersembunyi/idle animation, dan memancarkan `tick()` segera saat menjadi aktif,
     `resync()`, aplikasi kembali `ApplicationActive`, atau `Main.applyScreen()` selesai memetakan
     ulang surface. `Island` mem-bind `wallClock.active` ke kebutuhannya, me-refresh glance saat
     kembali ke mode `idle`, dan meneruskan `tick()` ke `HomePanel.refreshClock()`. `Main.qml`
     menginjeksi `WallClock` ke `Island`; test QML menginjeksi fake `{ active, tick(), resync() }`.
   - Test QML `test_idle_glance_follows_wall_clock`, `test_returning_to_idle_refreshes_glance`,
     `test_wall_clock_active_only_while_needed`, `test_panel_clock_follows_wall_clock` dan test C++
     `testWallClockResyncAndActivation`, `testWallClockTicksOnlyWhileActive` ditambahkan.
9. **Alert dan riwayat notifikasi dirapikan** (`qml/AlertView.qml`, `qml/NotificationsTab.qml`,
   `tests/tst_island.qml`, `tests/tst_notificationstab.qml`)
   - Alert notifikasi kini memakai tile ikon aplikasi, nama aplikasi + `now`, judul/isi,
     penanda merah untuk notifikasi kritis (`urgency >= 2`), divider, dan tombol aksi pill
     setinggi 28 px; ukuran pill 400 × 64 dan 400 × 100 dengan tombol tetap sama saat tidak
     di-hover (perilaku hover dijelaskan di poin 11).
   - Tab riwayat memakai header dengan badge baru/all seen, tombol **Clear all** pill, kartu
     aplikasi dua kolom ber-border halus dengan badge jumlah, baris yang menampilkan tombol
     hapus saat hover, dan empty state yang lebih jelas. Object name, sinyal, dan perilaku
     klik/hapus/clear yang diuji test lama dipertahankan; warna amber menyesuaikan tema
     terang/gelap.
10. **Alert Bluetooth dan privasi mikrofon/kamera yang jujur**
    (`src/bluetoothwatcher.{h,cpp}`, `qml/Main.qml`, `qml/AlertView.qml`, `qml/logic.js`,
    `qml/SettingsWindow.qml`)
    - `BluetoothWatcher` kini selalu membaca ulang `Connected` aktual dari `GetAll` BlueZ saat
      melaporkan perubahan koneksi (tidak memakai bool `PropertiesChanged` yang bisa basi),
      memakai token per path untuk membatalkan laporan lama, dan menjadikan perangkat yang sudah
      terhubung saat startup sebagai baseline tanpa alert.
    - Kegagalan connect/pair/disconnect (termasuk adapter mati/tidak ada dan error
      `org.bluez.Error.Failed` yang membungkus detail) dipancarkan lewat `deviceActionFailed`
      dan ditampilkan sebagai alert `device` berstatus `failed` dengan badge error serta pesan
      alasannya; alert sukses hanya muncul bila `Connected` benar-benar `true`. Alert perangkat
      masuk lewat `queueAlert` agar tidak menimpa alert lain/panel.
    - Alert privasi kini mencakup saat app mulai dan berhenti memakai mikrofon/kamera
      (`L.privacyChanges` → `on: true/false`), dengan ikon dan teks berbeda untuk on/off.
    - Label pengaturan disesuaikan agar menjelaskan cakupan baru; tidak ada perubahan config key,
      default, atau identitas upstream.
11. **Hover notifikasi panjang menampilkan isi lengkap**
    (`qml/AlertView.qml`, `qml/Island.qml`, `qml/logic.js`, `tests/tst_island.qml`,
    `tests/tst_logic.qml`)
    - Saat pointer berada di atas alert notifikasi (`Island.hovered`), judul dan isi berhenti
      elide dan membungkus ke kolom teks; tinggi kartu dihitung `L.notificationLayout()` dan
      lebar tetap 400. Notifikasi pendek tetap 64/100 px, sedangkan teks panjang tumbuh rapi
      dengan ikon aplikasi di atas dan tombol aksi tetap di bawah tanpa tertimpa.
    - Tinggi kartu dibatasi `maxAlertHeight` (sisa tinggi window dikurangi posisi island dan
      margin 8 px) agar tidak keluar kanvas `900×460`; bila isi lebih tinggi, teks dapat
      digulir dengan mouse wheel (`notificationScrollbar`) dan wheel tersebut tidak mengubah
      volume island. Keluar dari hover mengembalikan elide dan ukuran semula; timer
      `openOnHover` ditahan selama alert tampil agar hover baca notifikasi tidak membuka panel.
    - Test QML baru mencakup ekspansi teks panjang tanpa/tombol, penjepitan tinggi + scroll +
      volume tidak berubah, notifikasi pendek tetap ringkas, `openOnHover` menunggu, serta
      `alertSize`/`notificationLayout`; tidak ada timer/polling baru (hanya `WheelHandler`
      event-driven saat overflow) atau perubahan C++/D-Bus/config.
12. **Alert mute/unmute mikrofon dari tombol keyboard** (`qml/Main.qml`, `qml/AlertView.qml`,
    `qml/logic.js`, `qml/SettingsWindow.qml`, `tests/tst_logic.qml`, `tests/tst_island.qml`,
    `tests/tst_settings.qml`)
    - Tombol mute mikrofon laptop dan shortcut audio Plasma mengubah `muted` pada source input
      default (`SoundSource.defaultInput`). `Main.qml` mendengarkan `onMutedChanged` dan
      menampilkan `L.microphoneAlert(muted)` selama 1500 ms lewat `root.alert()` hanya bila
      `levelsReady && prefs.show.levels && !island.open`; alert memakai kind `microphone`.
    - `AlertView.qml` menampilkan `microphoneAlert` kompak 300 × `barHeight`: ikon
      `microphone-sensitivity-muted-symbolic` warna amber (`#ff9f0a`) + teks "Microphone muted",
      atau `audio-input-microphone-symbolic` warna hijau (`#30d158`) + teks "Microphone unmuted".
      Alert dianggap level-style (dibuang saat alert adzan tampil) dan mengikuti gating
      full-screen `prefs.fullScreen.levels` lewat `L.fullScreenAllowed`.
    - Label pengaturan dan pencarian diubah menjadi **Volume, brightness, microphone mute and
      power profile**. Perilaku tetap event-driven (tanpa timer/polling baru), tanpa perubahan
      C++/D-Bus/config key/identitas upstream.
13. **Test**: `tests/cpp/tst_instanceguard.cpp` dan `tests/cpp/tst_wifinetworks.cpp` baru; test
   PlasmaSettings (pilihan pengguna, pemulihan setelah "crash", OSD yang sudah off), test
   permission folder/file, test quoting autostart, test `PowerProfileWatcher`, test
   `WifiNetworks` (validasi password/keamanan, settings, dedup, error, format wire D-Bus), test
   watcher `BluetoothWatcher`, test `Screens` (`resolve` untuk pilihan tersimpan/fallback primer/
   display pertama, `describe` urutan & isi monitor, daftar singleton mengikuti layar saat ini),
   test QML opsi monitor & status koneksi (`logic.js`), persistensi/reset `Prefs.display.screen`,
   dan ComboBox monitor di Settings (pilihan, fallback monitor hilang, pemulihan saat monitor
   kembali); test QML untuk ukuran/isi alert `profile`, popup Wi-Fi/Bluetooth, tombol cepat, dan
   tinggi popup tanpa keluar kanvas; test QML glance/panel clock mengikuti `WallClock` dan test C++
   aktivasi/resync/periodik `WallClock`; test QML alert notifikasi (nama aplikasi, penanda
   urgensi, isi tidak menabrak divider/tombol), alert mute/unmute mikrofon (`test_microphone_alert`
   dan `test_microphone_mute_alert`), dan tombol Clear all riwayat (total 16 CTest target, 24 file
   QML, 15 test C++).

## 3. Build, test, dan install lokal

Dependensi build/runtime sudah terpasang di mesin ini (Qt 6.12.1, KF 6.33, LayerShellQt,
Plasma 6.8.4, `plasma-workspace`, `plasma-pa`, `wireplumber`, `networkmanager`,
`bluez-utils`, `spectacle`, `cmake`, `ninja`, `g++`).

```sh
cd /home/raihan/Workspace/coders/plasma-dynamic-island

cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local"

cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
cmake --install build
```

Catatan test:

- Jika dijalankan dari sesi KDE biasa, `ctest --test-dir build --output-on-failure` langsung
  lulus 16/16 test.
- Dari shell/SSH yang bukan sesi D-Bus asli (misalnya sandbox tool), test
  `cpp_watchers::fullScreenWatcherWithoutServiceLoadsNothing` butuh session bus yang bisa
  diautentikasi libdbus. Jalankan lewat `dbus-run-session -- ctest --test-dir build
  --output-on-failure`, atau lewat user manager:
  `systemd-run --user --wait --pipe --collect -q ctest --test-dir build --output-on-failure`.
- Test QML dijalankan `QT_QPA_PLATFORM=offscreen` oleh CTest; tidak mengambil layar/pointer.

Install user-side menaruh:

- `~/.local/bin/dynamic-island`
- `~/.local/share/applications/dynamic-island.desktop`
- `~/.local/share/dynamic-island/adzan.ogg`

Tidak perlu `sudo` untuk prefix `~/.local`. `packaging/aur/PKGBUILD` upstream tetap ada untuk
paket sistem `/usr`; kalau fork ini suatu saat dipaketkan, sesuaikan `pkgver()`/nama paket dan
ingat commit lokal ikut dihitung `git rev-list --count HEAD`.

Autostart login memakai standar XDG/KDE:
`~/.config/autostart/dynamic-island.desktop` dengan `Exec="/home/raihan/.local/bin/dynamic-island"`
(atau aktifkan **Settings → General → Start at login** di island setelah dijalankan). Di sesi
KDE dengan `systemd-xdg-autostart-generator`, file ini menjadi unit user
`app-dynamic\x2disland@autostart.service` yang dijalankan otomatis saat login.

Untuk sesi yang sedang berjalan tanpa lewat autostart, jalankan island manual lewat user
manager agar mendapat session D-Bus yang benar:

```sh
systemd-run --user --unit=dynamic-island-manual --collect \
  --setenv=XDG_RUNTIME_DIR=/run/user/1000 \
  --setenv=WAYLAND_DISPLAY=wayland-1 \
  --setenv=DISPLAY=:0 \
  --setenv=XDG_CURRENT_DESKTOP=KDE \
  --setenv=XDG_SESSION_TYPE=wayland \
  /home/raihan/.local/bin/dynamic-island
```

Cara paling aman menghentikan island yang berjalan adalah lewat user manager (atau kirim
`SIGTERM`); jangan `kill -9` kecuali terpaksa, karena SIGKILL tidak bisa memulihkan pengaturan
Plasma saat itu (akan dipulihkan pada start berikutnya atau `--restore-plasma`).

```sh
# hentikan (unit autostart hasil generator XDG; tanda kutip penting karena ada backslash)
systemctl --user stop 'app-dynamic\x2disland@autostart.service'
# atau jika dijalankan manual lewat systemd-run di atas:
systemctl --user stop dynamic-island-manual.service
# atau fallback tanpa systemd (SIGTERM memicu pemulihan Plasma):
pkill -TERM -x dynamic-island
```

## 4. Status instalasi di laptop ini

- Prefix: `~/.local` (bukan `/usr`); desktop entry di
  `~/.local/share/applications/dynamic-island.desktop`.
- Autostart: `~/.config/autostart/dynamic-island.desktop`; setelah reboot terverifikasi
  dijalankan systemd user sebagai `app-dynamic\x2disland@autostart.service` (generated dari
  autostart desktop entry).
- Cek cepat:

```sh
pgrep -a -f '/home/raihan/.local/bin/dynamic-island'
busctl --user list | grep -i alnyz
systemctl --user status 'app-dynamic\x2disland@autostart.service' --no-pager
grep -A5 '^\[dynamic-island\]' ~/.config/kglobalshortcutsrc
```

- Shortcut global (`Meta+N`, `Meta+Shift+V`) didaftarkan KGlobalAccel saat app berjalan.
  Ubah di **System Settings → Shortcuts → Dynamic Island**. Untuk memakai `Meta+V` bagi
  clipboard, lepas dulu `Meta+V` dari popup clipboard Plasma di halaman yang sama.
- Keterbatasan hardware mesin ini (Intel UHD 620 + NVIDIA MX230, proprietary `nvidia`):
  - Baris GPU upstream hanya membaca `amdgpu`, jadi grafik GPU tidak muncul di tab System;
    ini batasan upstream, bukan kerusakan instalasi.
  - `coretemp` tersedia → suhu CPU dan peringatan panas bekerja.
  - Baterai `BAT1`, backlight `intel_backlight`, LED Caps/Num Lock tersedia. Catatan batasan
    upstream: `src/systemstatus.cpp` membaca path baterai tetap `/sys/class/power_supply/BAT0/`,
    jadi pembacaan baterai belum menemukan `BAT1` di laptop ini sampai path tersebut ditangani
    (belum diubah di fork).
  - Tidak ada `wlan0` (koneksi lewat `eth0`); alert internet khusus Wi-Fi tidak relevan. Karena
    tidak ada adapter Wi-Fi, daftar/scan/koneksi Wi-Fi live tidak dapat diverifikasi di mesin ini
    (diverifikasi lewat unit test dan QML mock). Adapter Bluetooth terdeteksi tetapi biasanya
    soft-blocked/powered off; toggle radio di popup kini mengangkat soft block `rfkill` sebelum
    `bluetoothctl power on`, sehingga bisa dinyalakan dari island. Scan/pair live belum diuji
    end-to-end.
  - `checkupdates` (`pacman-contrib`) tersedia; fitur hitungan update default-nya mati
    (Settings → Idle → Updates).
  - Kontrol volume memakai `plasma-pa`/`plasma-workspace` private QML module; update Plasma
    bisa mengubah API tersebut (risiko yang sama seperti upstream).

## 5. Keamanan dan privasi

- **Data pribadi**:
  - `~/.config/dynamic-island.conf` dibuat `0600` dan bisa berisi URL iCal rahasia.
  - `~/.local/share/dynamic-island/` dan subfoldernya `0700`; file catatan, To-Do, riwayat
    notifikasi, clipboard, dan state Plasma `0600`.
  - Jangan bagikan file-file ini; URL iCal rahasia Google berfungsi seperti kata sandi.
- **State Plasma**: `plasma-state.json` hanya berisi boolean/presence dan nama desktop entry
  aplikasi. File ini sementara dan dihapus setelah restore berhasil. Jika island mati paksa,
  restore otomatis terjadi saat start berikutnya.
- **Proses dan D-Bus**: aplikasi berjalan tanpa sandbox dengan hak user biasa. Ia memanggil
  D-Bus sesi (`org.freedesktop.Notifications`, `org.kde.KWin`, MPRIS, KGlobalAccel,
  NetworkManager/UPower/portal bila relevan) dan D-Bus sistem (termasuk NetworkManager untuk
  daftar/koneksi Wi-Fi dan BlueZ untuk perangkat Bluetooth), serta membaca `/proc`, `/sys`.
- **Perintah eksternal**: nama desktop entry untuk `gtk-launch` divalidasi regex
  `^[\w.-]+$`; input KWin script di-quote dengan JSON. Upgrade update memilih `paru -Syu`,
  `yay -Syu`, atau `sudo pacman -Syu` di terminal `konsole`; ini aksi eksplisit pengguna.
  Pairing Bluetooth memakai argumen terstruktur
  `bluetoothctl --agent NoInputNoOutput --timeout 25 pair <MAC>` dengan MAC tervalidasi dan tanpa
  shell.
- **Password Wi-Fi**: hanya dikirim sebagai secret D-Bus ke NetworkManager; island tidak
  menuliskannya ke config/log sendiri dan tidak pernah memasukkannya ke argumen proses. Teks
  password di form popup dibuang saat submit, batal, atau popup ditutup.
- **Jaringan**: semua fitur jaringan bisa dimatikan di Settings. Endpoint HTTP polos
  `ping.archlinux.org/nm-check.txt` hanya untuk deteksi online/offline; tidak mengirim data
  pengguna. Pertimbangkan mematikan alert internet bila tidak ingin koneksi HTTP polos.
- **Plasma config**: fork ini tidak lagi menghapus `ShowPopups` milik pengguna secara
  membabi buta atau menyalakan OSD yang sengaja dimatikan. Restore hanya menyentuh key yang
  pernah diubahnya. Jangan mengedit `plasmarc`/`plasmanotifyrc` untuk aplikasi yang sama
  bersamaan dengan island berjalan; restart island setelah mengubahnya.

## 6. Pemeliharaan dan sinkronisasi upstream

Sebelum update, lihat status dan commit lokal:

```sh
cd /home/raihan/Workspace/coders/plasma-dynamic-island
git status --short --branch
git log --oneline upstream/main..main
```

Sinkronisasi:

```sh
git fetch upstream
git log --oneline main..upstream/main       # lihat commit baru upstream
git diff main...upstream/main --stat        # lihat file yang berubah
git merge --ff-only upstream/main           # jika belum ada divergensi; jika tidak, merge/rebase biasa
# selesaikan konflik (paling mungkin di src/plasmasettings.cpp, src/main.cpp, qml/Main.qml,
# src/*store.cpp, CMakeLists.txt, FORK.md/README)
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
# hentikan island yang berjalan dulu sebelum install ulang:
systemctl --user stop 'app-dynamic\x2disland@autostart.service' 2>/dev/null || true
cmake --install build
# jalankan lagi setelah binary terpasang:
systemctl --user start 'app-dynamic\x2disland@autostart.service'
```

Setelah update upstream yang menyentuh perilaku Plasma OSD/popup, cek ulang test
`cpp_watchers`, lalu uji stop/start island dan bandingkan `plasmarc`/`plasmanotifyrc`
sebelum/sesudah stop. Jangan force-push ke `upstream`; fork lokal tidak perlu PR ke upstream
kecuali ingin menyumbang perbaikan.

Konvensi commit upstream (lihat `CONTRIBUTING.md`): pesan lowercase `type: ringkasan
perubahan untuk pengguna`, tipe `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`,
`chore`. Satu topik per commit/PR; perubahan perilaku disertai test.

## 7. Repo GitHub dan sinkronisasi fork

Fork ini sudah dibuat sebagai repo publik di
[`ReyyIchiro/plasma-dynamic-island`](https://github.com/ReyyIchiro/plasma-dynamic-island) dengan
`origin` mengarah ke repo tersebut dan `upstream` tetap ke Alnyz/dynamic-island:

```sh
git remote -v
# origin    https://github.com/ReyyIchiro/plasma-dynamic-island.git
# upstream  https://github.com/Alnyz/dynamic-island.git

# dorong perubahan lokal fork ke repo sendiri:
git push origin main

# ambil pembaruan upstream tanpa mendorong apa pun:
git fetch upstream
```

Jangan mendorong commit lokal ke remote `upstream` (URL push upstream juga mengarah ke
Alnyz/dynamic-island; jangan `git push upstream`). Untuk menjadikan repo privat:
`gh repo edit ReyyIchiro/plasma-dynamic-island --visibility private`.

### Jika nanti ingin rebrand total

Sengaja tidak dilakukan sekarang. Identitas `dynamic-island` terikat di banyak tempat:
`CMakeLists.txt` (target/binary/project), URI QML `Island` + `import Island` di QML,
`main.cpp` (`desktopFileName`, nama aplikasi, D-Bus), `data/dynamic-island.desktop.in`,
`data/kwin/fullscreen.js` dan `src/fullscreenwatcher.cpp` (nama service/path/script),
`src/windowactivator.cpp` (D-Bus interface/path, script name), `src/plasmasettings.cpp`
dan path config/data, `src/appconfig.cpp`, `packaging/aur/PKGBUILD`, README/FORK, serta
resource `:/data/...`. Rebrand akan memutus shortcut, autostart, dan config lama; lakukan
hanya dengan rencana migrasi.

## 8. Uninstall / rollback / pemulihan

Hentikan island dengan normal lalu pulihkan Plasma:

```sh
systemctl --user stop 'app-dynamic\x2disland@autostart.service' 2>/dev/null || true
# jika perlu memulihkan paksa (hanya saat island tidak berjalan):
~/.local/bin/dynamic-island --restore-plasma
```

Hapus instalasi user-side:

```sh
rm -f ~/.local/bin/dynamic-island
rm -f ~/.local/share/applications/dynamic-island.desktop
rm -f ~/.local/share/dynamic-island/adzan.ogg
rm -f ~/.config/autostart/dynamic-island.desktop
systemctl --user daemon-reload
update-desktop-database ~/.local/share/applications 2>/dev/null || true
kbuildsycoca6 --noincremental 2>/dev/null || true
```

Hapus data pengguna hanya jika yakin (berisi catatan, clipboard, To-Do, notifikasi, URL
kalender di config):

```sh
rm -rf ~/.local/share/dynamic-island
rm -f ~/.config/dynamic-island.conf
```

Rollback kode lokal: `git reset --hard upstream/main` (hati-hati menghapus commit lokal; buat
branch cadangan dulu: `git branch backup-fork-lokal`).

## 9. Troubleshooting cepat

- **Island tidak muncul setelah login**: cek autostart ada dan executable bisa dieksekusi;
  jalankan manual lewat user manager seperti perintah di atas, lihat stderr/journal.
- **Plasma OSD/popup tetap mati setelah crash**: jalankan
  `~/.local/bin/dynamic-island --restore-plasma` setelah memastikan tidak ada proses island.
- **Dua island**: fork ini menolak instance kedua; jika masih melihat dua, kemungkinan ada
  binary upstream lain di `/usr/bin/dynamic-island` yang jalan bersamaan. Cek
  `pgrep -a dynamic-island` dan `command -v dynamic-island`.
- **Shortcut tidak jalan**: buka System Settings → Shortcuts → Dynamic Island; pastikan
  island berjalan, lalu reset/assign ulang shortcut.
- **Test gagal `other.isConnected()`**: jalankan test di sesi KDE asli atau lewat
  `dbus-run-session`/`systemd-run --user` seperti bagian 3.
- **Reset fitur**: hentikan island, lalu hapus `~/.config/dynamic-island.conf`; data catatan,
  clipboard, To-Do, dan riwayat notifikasi tetap aman di `~/.local/share/dynamic-island/`.

## 10. Lisensi

MIT, lihat `LICENSE`. Lisensi mempertahankan baris asli `Copyright (c) 2026 Alnyz` dan
menambahkan baris `Copyright (c) 2026 ReyyIchiro (fork modifications)`; jangan menghapus baris
asli saat memperbarui file. Semua perubahan lokal tetap di bawah MIT; hormati lisensi dan atribusi
upstream saat fork ini dipublikasikan.
