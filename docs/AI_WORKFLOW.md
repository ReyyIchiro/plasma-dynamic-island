# Alur Kerja AI (`plasma-dynamic-island`)

Dokumen ini adalah panduan prosedural untuk AI agent yang bekerja di fork
`ReyyIchiro/plasma-dynamic-island`. Kontrak wajib, batas wewenang, dan Definition of Done ada di
[`AGENTS.md`](../AGENTS.md); peta dokumen ada di [`docs/INDEX.md`](INDEX.md); arsitektur runtime
ada di [`docs/ARCHITECTURE.md`](ARCHITECTURE.md). Jangan menduplikasi fakta yang sudah dimiliki
dokumen tersebut — tautkan saja.

---

## 1. Prinsip kerja

1. **Riset sebelum edit.** Jangan menebak API Qt/KF6/Plasma/D-Bus, bentuk data, atau perilaku
   kode. Buktikan dari source, test, header terpasang, dokumentasi resmi/Context7, atau
   introspeksi runtime.
2. **Perubahan sekecil mungkin, dampak selengkap mungkin.** Minimalkan diff dan ketergantungan
   baru, tetapi selesaikan integrasinya sampai tuntas (backend → wiring → UI → setting → test →
   dokumentasi).
3. **Aman secara default.** Data pengguna dan setting Plasma tidak boleh rusak; permission
   privat; kegagalan fitur tambahan tidak boleh menjatuhkan island.
4. **Terukur.** Island hidup sepanjang hari: utamakan event/sinyal, timer hanya saat fitur
   aktif/terlihat, ukur CPU/memori untuk perubahan animasi/timer/loop.
5. **Bukti, bukan klaim.** Laporkan hanya yang benar-benar dijalankan dan diamati. Sertakan
   perintah dan hasilnya di laporan akhir.

---

## 2. Protokol riset wajib

Sebelum menyentuh kode/konfigurasi, lakukan urutan ini dan catat temuan penting:

### 2.1 Repo dan kondisi kerja

```sh
cd /home/raihan/Workspace/coders/plasma-dynamic-island
git status -sb
git log --oneline -8
git log --oneline upstream/main..main
git remote -v
```

- Pastikan `origin` = `ReyyIchiro/plasma-dynamic-island`, `upstream` = `Alnyz/dynamic-island`.
- Jangan menimpa perubahan lokal yang bukan milikmu. Jika working tree kotor, pahami dulu
  pemiliknya.

### 2.2 Source dan test yang relevan

- Baca dokumen yang relevan (`AGENTS.md`, `docs/INDEX.md`, `docs/ARCHITECTURE.md`, `FORK.md`,
  `README.md`, `CONTRIBUTING.md`).
- Cari simbol/file dengan `rg`/grep; baca implementasi + test yang menguji perilaku itu.
- File kunci sering kali: `CMakeLists.txt`, `qml/Main.qml`, `qml/Island.qml`,
  `qml/AlertView.qml`, `qml/logic.js`, `qml/Prefs.qml`, `qml/SettingsWindow.qml`,
  `src/plasmasettings.{h,cpp}`, `src/main.cpp`.

### 2.3 Library, API, dan integrasi Plasma

- **Qt / KDE Frameworks / LayerShellQt / libdbus**: bila Context7 tersedia, panggil Context7
  untuk dokumentasi library yang dipakai; verifikasi juga dengan header terpasang
  (`pkg-config --cflags`, `/usr/include/...`) dan compile nyata. Jangan mengandalkan hafalan.
- **D-Bus / Plasma**: cek nama service, object path, interface, method, tipe argumen pada source
  upstream/Plasma di mesin ini atau lewat introspeksi read-only:

  ```sh
  # jalankan lewat user manager karena shell tool bisa berada di luar sesi D-Bus asli
  systemd-run --user --wait --pipe --collect -q \
    busctl --user introspect org.kde.plasmashell /org/kde/osdService
  systemd-run --user --wait --pipe --collect -q \
    busctl --user list --no-pager | grep -i -E 'kwin|plasmashell|power|notif'
  ```

- **API privat Plasma** (`org.kde.plasma.private.mpris`, `org.kde.plasma.private.volume`,
  `org.kde.osdService.powerProfileChanged`, JobView, NotificationManager): isolasi di file yang
  sudah ada, beri fallback aman (gagal = diam, bukan crash), dan tambahkan test pesan D-Bus
  buatan. Jangan menyebarkan import privat ke file baru.
- **Perilaku systemd/XDG autostart**: unit generated bernama
  `app-dynamic\x2disland@autostart.service`; selalu kutip di shell.

### 2.4 Data, privasi, dan keamanan

- Identifikasi data pribadi yang tersentuh (`dynamic-island.conf` bisa berisi URL iCal rahasia;
  clipboard, notes, todo, riwayat notifikasi, `plasma-state.json`).
- Jangan pernah mencetak/menempel isi data ini ke output, issue, atau commit.
- Pastikan rencana penulisan file: `QSaveFile` atomik, folder `0700`, file `0600`, aman terhadap
  file rusak/versi lama, dan test memakai `QTemporaryDir`.

---

## 3. Loop kerja standar

1. **Baca + riset** (bagian 2).
2. **Rencanakan** perubahan minimal dan lengkap; tulis daftar file yang akan diubah.
3. **Implementasi** mengikuti pola sekitar (C++/QML/CMake).
4. **Tambahkan test** yang gagal tanpa perubahanmu dan lulus setelahnya (C++/QML sesuai jenis).
5. **Build**:

   ```sh
   cmake -S . -B build -G Ninja \
     -DCMAKE_BUILD_TYPE=RelWithDebInfo \
     -DCMAKE_INSTALL_PREFIX="$HOME/.local"
   cmake --build build -j"$(nproc)"
   ```

6. **Test penuh** lewat user manager agar mendapat session D-Bus asli:

   ```sh
   systemd-run --user --wait --pipe --collect -q \
     -p WorkingDirectory=/home/raihan/Workspace/coders/plasma-dynamic-island \
     ctest --test-dir build --output-on-failure
   ```

   Target acuan: **16/16 lulus** (1 test QML yang menjalankan 24 file `tests/tst_*.qml` + 15 test
   C++). Jangan menurunkan cakupan test atau membuat test lulus semu.

7. **Dokumentasi**: perbarui `docs/CHANGELOG.md` (wajib) dan dokumen terkait sesuai matriks di
   bagian 6.
8. **Install/verifikasi live** hanya jika perubahan menyentuh runtime (bagian 5.3–5.4).
9. **Review diff, commit, push** ke `origin main` saja (bagian 7).

Untuk perubahan docs-only: minimal `git diff --check`, verifikasi link/path, dan konsistensi
fakta terhadap source; test/build tidak perlu dijalankan ulang bila tidak ada perubahan kode.

---

## 4. Playbook fitur dan pola integrasi

### 4.1 Menambah alert atau jenis event baru

Ikuti rantai lengkap (contoh terbaru: power-profile alert):

1. **Sumber event**:
   - watcher C++ baru di `src/foo.{h,cpp}` (kelas `QObject`, daftarkan di `qt_add_qml_module`
     pada `CMakeLists.txt`; untuk watcher D-Bus monitor pakai libdbus read-only seperti
     `powerprofilewatcher.cpp`);
   - atau sinyal/timer yang sudah ada di `Main.qml`/`SystemStatus`/watcher lain.
2. **Wiring di `qml/Main.qml`**:
   - instansiasi watcher;
   - gate setting (`prefs.show.*`), panel terbuka (`!island.open`), kesiapan startup
     (`root.levelsReady` bila perlu), DND (`SystemStatus.dndActive(fullScreen.active)`);
   - pilih `root.alert(...)` (langsung) atau `queueAlert`/`urgentAlert` (menunggu);
   - tentukan durasi alert;
   - tambahkan ke logika prayer-drop bila termasuk level-style.
3. **Logika murni di `qml/logic.js`**: mapping, ukuran `alertSize(kind, ...)`, aturan
   `fullScreenAllowed(a, f)`; jangan menaruh perhitungan di QML item.
4. **Tampilan di `qml/AlertView.qml`** (atau panel terkait): tambahkan elemen dengan
   `objectName` yang jelas untuk test; pastikan elide/lebar aman di semua tema dari
   `themeColors()`.
5. **Setting bila perlu**: default di `qml/Prefs.qml`, kontrol di `qml/SettingsWindow.qml`,
   gating `fullScreen.*` di `Prefs.qml`/`Main.qml`/`logic.js`, dan dokumentasi pengguna di
   `README.md` bila relevan.
6. **Test**:
   - `tests/tst_logic.qml`: `alertSize`, mapping, `fullScreenAllowed`;
   - `tests/tst_island.qml`: `showAlert` + cek `visible`/teks via `findChild(island, "...")`;
   - `tests/cpp/tst_watchers.cpp`: watcher D-Bus dengan `DBusMessage` buatan (positif + kasus
     harus diabaikan); tambahkan source watcher ke target `tst_watchers` dan source utama di
     `CMakeLists.txt` bila perlu.
7. **Dokumentasi**: `docs/ARCHITECTURE.md` (alur, ukuran/durasi, integrasi), `FORK.md` bila
   perilaku fork, `docs/CHANGELOG.md`.

### 4.2 Menambah setting/preferensi

1. Tambah default di `qml/Prefs.qml` pada kategori yang tepat.
2. Perhatikan `Prefs.reset()`: data pribadi (URL kalender, `lastPlace`, `adzanFile`, tools/links,
   colors, history known/lastSeen) tidak di-reset; setting tampilan/perilaku di-reset.
3. Pakai binding langsung di `Main.qml`/QML lain; tidak perlu menambah kode C++ bila setting
   hanya dikonsumsi QML.
4. Tambah test di `tests/tst_prefs.qml` bila perilaku schema penting.
5. Perbarui `README.md` (Settings) dan `docs/ARCHITECTURE.md` bila memengaruhi alur.

### 4.3 Menyimpan data baru / mengubah storage

- Wajib: `QSaveFile` atomik, `QDir().mkpath`, permission folder `0700`, file `0600`, ratakan
  permission file lama saat dibaca, tangani file rusak tanpa crash (kembalikan kosong).
- Jangan menyimpan secret di log; jangan menaruh data pribadi di `~/.cache` atau path publik.
- Jika menambah field ke `dynamic-island.conf`, pastikan kompatibel dengan `Prefs` upstream dan
  `reset()`.
- Test C++ dengan `QTemporaryDir`; cek permission eksplisit dan isi file setelah operasi.
- Jangan pernah menulis/menghapus `~/.config/plasmarc` atau `~/.config/plasmanotifyrc` selain
  lewat `PlasmaSettings`.

### 4.4 Integrasi D-Bus/KWin/Plasma

- **Monitor read-only**: gunakan `dbus_bus_get_private` + `BecomeMonitor` + aturan spesifik,
  lalu `QSocketNotifier` → `read_write`/`dispatch` (lihat `jobwatcher.cpp`,
  `notificationwatcher.cpp`, `powerprofilewatcher.cpp`). Jangan mengirim pesan di koneksi
  monitor; aksi balasan pakai koneksi QtDBus terpisah.
- **Validasi pesan**: cek destination, path, interface, member, dan tipe argumen sebelum
  memproses; abaikan pesan lain dengan aman.
- **KWin script**: tulis file sementara di cache, quote input dengan JSON, unload/bersihkan
  setelah dipakai; jangan interpolasi string mentah.
- **Suppression Plasma**: hanya lewat `PlasmaSettings` (snapshot → tulis dengan
  `KConfig::Notify` + `syncNow()` → restore). Pertahankan sifat: pengguna yang sudah mematikan
  fitur tidak diambil alih; state recovery `0600`/`0700`; crash recovery di constructor;
  `--restore-plasma` untuk manual.
- **Test**: tambah kasus di `tests/cpp/tst_watchers.cpp` (konstruksi `DBusMessage` atau file
  config di `QTemporaryDir`); jangan bergantung pada layanan live untuk unit test.

### 4.5 Perubahan visual/panel QML

- Logika murni masuk `qml/logic.js` atau properti read-only di `Island.qml`; hindari duplikasi
  konstanta antara QML dan JS.
- Jaga `InputRegion`: `island.inputRect` harus diperbarui saat posisi/ukuran berubah; rect
  kosong otomatis menjadi `1×1` di `InputRegion.set`.
- Jaga ukuran/animasi tetap ringan saat idle (`wantsLevel`, `animateOnHoverOnly`, timer berhenti
  saat panel tertutup).
- Beri `objectName` pada elemen yang diuji dan tambahkan test offscreen (`tests/tst_*.qml`).

### 4.6 Performa dan keamanan (gate wajib)

Sebelum menganggap selesai, jawab eksplisit:

- Apakah ada timer/poll baru? Kapan berjalan, kapan berhenti? (Harus terikat setelan/fitur.)
- Apakah ada I/O/jaringan/parsing di UI thread? (Pindahkan/async/bounded.)
- Apakah ukuran list/history/cache/retensi dibatasi?
- Apakah input D-Bus/eksternal divalidasi? Ada shell interpolation? Ada `QProcess` argumen
  terstruktur? Permission/file atomik benar?
- Apakah fitur mengirim data keluar? Minimal data, switch Settings, dokumentasi `README.md`.
- Ukur bila relevan:

  ```sh
  systemd-run --user --wait --pipe --collect -q \
    systemctl --user show 'app-dynamic\x2disland@autostart.service' \
    -p CPUUsageNSec,MemoryCurrent --no-pager
  # atau dari sesi user biasa:
  top -p "$(pgrep -x dynamic-island)"
  ```

  Bandingkan sebelum/sesudah untuk perubahan animasi/timer/loop; jangan mengubah beban kerja
  pengguna hanya untuk benchmark.

---

## 5. Verifikasi

### 5.1 Test offscreen (tidak menyentuh layar/pointer/keyboard asli)

```sh
# Satu file QML (jalankan di background bila lama; tst_island bisa ~1 menit)
QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner \
  -input tests/tst_logic.qml -import build

QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner \
  -input tests/tst_island.qml -import build

# Satu test C++ (dari folder build atau langsung binary)
ctest --test-dir build -R cpp_watchers --output-on-failure
./build/tst_appconfig
```

- `cpp_watchers` butuh session D-Bus asli → jalankan lewat `systemd-run --user ...` atau
  `ctest` penuh lewat user manager.
- `cpp_mpriseeks` otomatis memakai `dbus-run-session` (bus privat).
- Test tidak boleh membuka layar asli, screenshot, atau menggerakkan pointer/keyboard asli.
- Perbaikan bug harus memiliki test regresi yang gagal sebelum fix dan lulus sesudahnya.

### 5.2 CTest penuh

```sh
systemd-run --user --wait --pipe --collect -q \
  -p WorkingDirectory=/home/raihan/Workspace/coders/plasma-dynamic-island \
  ctest --test-dir build --output-on-failure
```

Catat jumlah lulus/gagal dan nama test yang gagal bila ada; jangan lanjut commit/push sebelum
semua lulus (atau jelaskan kegagalan lingkungan yang terverifikasi bukan regresi).

### 5.3 Install dan restart aman (perubahan runtime)

```sh
# 1) Hentikan normal (SIGTERM -> restore Plasma)
systemctl --user stop 'app-dynamic\x2disland@autostart.service'

# 2) Install user-level
cmake --install build

# 3) Jalankan lagi
systemctl --user start 'app-dynamic\x2disland@autostart.service'
```

- Jangan `kill -9`. Jika terpaksa crash/kill, start berikutnya atau
  `~/.local/bin/dynamic-island --restore-plasma` memulihkan state Plasma (hanya saat island
  tidak berjalan).
- Jangan install/restart saat pengguna sedang memakai fitur yang terganggu tanpa alasan jelas.

### 5.4 Verifikasi live tanpa input/layar asli

```sh
systemd-run --user --wait --pipe --collect -q bash -c '
  systemctl --user show "app-dynamic\x2disland@autostart.service" \
    -p ActiveState,SubState,MainPID --no-pager
  journalctl --user --unit="app-dynamic\x2disland@autostart.service" \
    --since "2 minutes ago" -p warning --no-pager
  busctl --user list --no-pager | grep -i io.github.alnyz.DynamicIsland
  grep -A2 "^\[OSD\]" ~/.config/plasmarc
  stat -c "%a %n" ~/.local/share/dynamic-island/plasma-state.json
'
```

Interpretasi:

- Unit `active/running`; journal bersih (tidak ada warning/error baru).
- Service `io.github.alnyz.DynamicIsland` dimiliki proses island (dari `FullScreenWatcher`).
- Saat `Show → levels` aktif dan OSD asli tadinya enabled: `[OSD] Enabled=false`, dan
  `plasma-state.json` ada dengan mode `600`. Saat island dihentikan normal: OSD kembali ke nilai
  semula dan `plasma-state.json` hilang.
- Jangan mencetak isi `dynamic-island.conf`, clipboard, notes, riwayat notifikasi, atau isi
  `plasma-state.json` ke output/commit.
- Untuk menguji fitur yang butuh buka/tutup panel, lebih baik andalkan test offscreen + logika
  murni. Jika benar-benar perlu uji live (mis. watcher D-Bus), gunakan introspeksi D-Bus/file dan
  **jangan** mengambil screenshot atau menggerakkan pointer/keyboard asli. Kembalikan state
  pengguna (mis. profil daya) ke nilai semula setelah uji.

### 5.5 Verifikasi perubahan docs-only

```sh
git diff --check
# cek semua link relatif di AGENTS.md/docs/*.md menunjuk file yang ada
# baca ulang klaim angka/nama file/test terhadap source
```

---

## 6. Disiplin dokumentasi

Setiap commit **wajib** menambah entri di [`docs/CHANGELOG.md`](CHANGELOG.md). Selain itu
perbarui dokumen sesuai jenis perubahan:

| Jenis perubahan | Dokumen |
|---|---|
| Semua perubahan | `docs/CHANGELOG.md` |
| Perilaku fork, operasional, keamanan, autostart, pemulihan Plasma, sinkronisasi upstream | `FORK.md` |
| Alur/komponen baru, D-Bus/Plasma/KWin, storage, jaringan, performa, arsitektur test | `docs/ARCHITECTURE.md` |
| Aturan/prosedur kerja AI, perintah, playbook | `AGENTS.md` dan/atau `docs/AI_WORKFLOW.md` |
| Fitur yang terlihat pengguna (ringkasan fitur/setting) | `README.md` (jika relevan; jaga atribusi upstream & lisensi) |

Jangan menulis fakta yang sama di banyak dokumen secara berbeda: tentukan pemilik topik
(`docs/INDEX.md`) dan tautkan. Jika fakta berubah, perbarui **semua** dokumen yang menyebutnya
dalam commit yang sama.

Format wajib entri changelog:

```md
## YYYY-MM-DD — <type>: <ringkasan>

- **Perubahan:** ...
- **Alasan/dampak:** ...
- **Dokumen diperbarui:** ...
- **Verifikasi:** <perintah + hasil ringkas>
```

`<type>` mengikuti konvensi upstream: `feat`, `fix`, `perf`, `refactor`, `test`, `docs`,
`build`, `chore`.

---

## 7. Git, commit, dan push

```sh
git diff --check
git status --short
git add <file-yang-diubah>
git commit -m "<type>: <ringkasan bahasa Inggris lowercase>"
git push origin main
```

- Pesan commit: lowercase `type: ringkasan`, satu topik, menjelaskan perubahan untuk pengguna.
- **Push hanya ke `origin main`**; jangan pernah push ke `upstream`, force-push, atau buka PR
  upstream tanpa permintaan eksplisit.
- Jangan commit `build/`, file sementara, data pengguna, secret, atau output berisi data pribadi.

---

## 8. Sinkronisasi upstream

```sh
git fetch upstream
git log --oneline main..upstream/main
git diff main...upstream/main --stat
# merge/rebase sesuai kebutuhan; selesaikan konflik (sering di src/plasmasettings.cpp,
# src/main.cpp, qml/Main.qml, store, CMakeLists.txt, FORK.md/README)
cmake --build build -j"$(nproc)"
systemd-run --user --wait --pipe --collect -q \
  -p WorkingDirectory=/home/raihan/Workspace/coders/plasma-dynamic-island \
  ctest --test-dir build --output-on-failure
```

- Setelah merge upstream: cek ulang apakah upstream mengubah API/watcher/privasi/Plasma
  suppression, jalankan test penuh, lalu verifikasi live stop/start (bagian 5.3–5.4) sebelum
  install jika perilaku Plasma berubah.
- Perbarui `FORK.md` (dan `docs/CHANGELOG.md`) setelah sinkronisasi.
- Jangan memakai `git reset --hard`/`git checkout --` pada perubahan pengguna tanpa izin.

---

## 9. Kapan harus bertanya kepada pengguna

Riset dulu selama jawaban bisa ditemukan di repo/dokumentasi/runtime. Ajukan pertanyaan pilihan
jelas hanya jika keputusan berdampak besar dan ambigu, misalnya:

- rebrand total/rename identitas aplikasi atau migrasi data;
- perubahan kebijakan privasi/keamanan yang menambah data keluar atau melonggarkan permission;
- menghapus data pengguna, uninstall, mengubah unit/daemon sistem, menambah dependensi sistem
  (`pacman`/`sudo`);
- push force, menulis ke repo lain, atau permintaan yang bertentangan dengan aturan di
  `AGENTS.md`.

---

## 10. Daftar jebakan umum

- Lupa mendaftarkan source/QML baru di `CMakeLists.txt` → build/test tidak memuatnya.
- Lupa source watcher di target `tst_watchers` atau test C++ baru di `add_test`.
- Test QML mengandalkan `objectName` yang belum ditambahkan di `AlertView.qml`/`Island.qml`.
- Menambah timer periodik yang selalu hidup atau memicu repaint saat panel tertutup.
- Menulis `plasmarc`/`plasmanotifyrc` langsung atau saat island berjalan.
- Melupakan restore Plasma saat exit/crash, atau mengambil alih OSD/popup yang sengaja dimatikan
  pengguna.
- Menyebarkan API privat Plasma ke file baru; lupa fallback saat D-Bus gagal.
- Menulis file data tanpa `QSaveFile`/permission `0700`/`0600`.
- Menguji dengan `kill -9` sehingga state Plasma recovery tertinggal tanpa dipahami.
- Menganggap `powerprofilesctl set ...` memicu alert `profile` (tidak; hanya permintaan OSD
  Plasma yang dipantau).
- Menganggap `SystemStatus` membaca baterai di `BAT1` (kode upstream membaca path tetap `BAT0`).
- Menjalankan `systemctl --user`/`busctl --user` langsung dari shell tool yang bukan sesi user
  (gunakan `systemd-run --user`).
- Mencetak data pribadi ke output atau commit.
