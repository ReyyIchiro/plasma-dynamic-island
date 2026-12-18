# Panduan AI untuk Fork `plasma-dynamic-island`

Dokumen ini adalah **kontrak wajib** untuk semua AI agent (OpenCode, Claude Code, Codex, Gemini CLI,
Copilot, Cursor, dan tool lain) yang bekerja di repository ini. Dibaca otomatis atau sebelum
menyentuh file apa pun.

Repository ini adalah **fork pribadi** milik `ReyyIchiro` dari
[`Alnyz/dynamic-island`](https://github.com/Alnyz/dynamic-island). Ini bukan repo upstream.
Semua perubahan lokal harus menjaga identitas aplikasi upstream dan tidak boleh merusak
kompatibilitas sinkronisasi upstream.

> **Sebelum mengubah apa pun, baca berurutan:**
> 1. File ini (`AGENTS.md`)
> 2. [`docs/INDEX.md`](docs/INDEX.md)
> 3. [`docs/AI_WORKFLOW.md`](docs/AI_WORKFLOW.md)
> 4. [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
> 5. [`docs/CHANGELOG.md`](docs/CHANGELOG.md)
> 6. [`FORK.md`](FORK.md)
> 7. Source code + test yang relevan dengan perubahan

Dokumen ini sengaja tegas dan ringkas. Detail teknis ada di dokumen yang ditautkan; semuanya
saling melengkapi.

---

## 1. Identitas dan batas repository

- Repo git: `ReyyIchiro/plasma-dynamic-island` (publik).
- Remote:
  - `origin` = `https://github.com/ReyyIchiro/plasma-dynamic-island.git` — **satu-satunya tujuan push**.
  - `upstream` = `https://github.com/Alnyz/dynamic-island.git` — **hanya untuk fetch/sinkronisasi**.
- Branch kerja: `main`.
- Nama repo boleh `plasma-dynamic-island`, tetapi identitas aplikasi **tetap upstream**:
  - binary/target `dynamic-island`
  - QML module URI `Island`
  - D-Bus service `io.github.alnyz.DynamicIsland`
  - path config/data `dynamic-island`
  - desktop file `dynamic-island.desktop`
  - shortcut GlobalAccel component `dynamic-island`
- Jangan melakukan rebrand total tanpa instruksi eksplisit + rencana migrasi. Daftar titik
  ikatan identitas ada di [`FORK.md`](FORK.md) bagian 7.
- **Jangan pernah `git push upstream`**, force-push, atau membuka PR ke upstream kecuali pemilik
  repo memintanya. Push hanya ke `origin main`.
- Jangan `git reset --hard`, `git checkout --`, rebase, atau menghapus commit/file milik pengguna
  tanpa izin eksplisit. Periksa `git status` dulu; perubahan yang tidak kamu buat adalah milik
  pengguna.

---

## 2. Bahasa dan pengalaman pengguna

- Saat berkomunikasi dengan pemilik fork, gunakan **Bahasa Indonesia**.
- Code comment mengikuti gaya repo: bahasa Inggris, singkat, menjelaskan **mengapa**, bukan
  mengulang apa yang kode sudah jelas lakukan.
- Commit message mengikuti konvensi upstream: lowercase `type: ringkasan dalam bahasa Inggris`,
  tipe `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`, atau `chore`. Satu topik per
  commit.
- Jangan membuat klaim "sudah teruji" atau "sudah jalan" tanpa benar-benar menjalankan
  verifikasinya. Laporkan perintah yang dijalankan dan hasilnya.

---

## 3. Aturan keras (tidak boleh dilanggar)

### Research-first — wajib sebelum mengubah apa pun

Sebelum mengedit kode, konfigurasi, atau perintah yang menyentuh sistem:

1. Baca dokumen di bagian atas dan source/test yang relevan. Jangan bertanya/menebak jika jawabannya
   bisa ditemukan di repo.
2. Cek kondisi git: branch, perubahan lokal, commit lokal vs upstream (`git status -sb`,
   `git log --oneline upstream/main..main`).
3. Untuk API/library/framework (Qt 6, KF6, KDE Plasma, LayerShellQt, libdbus, D-Bus,
   PipeWire, CMake): verifikasi lewat **source code, header terpasang, dokumentasi resmi/Context7,
   atau introspeksi runtime** (`busctl introspect`, `pkg-config`, test). Jangan mengandalkan hafalan
   atau blog lama. Jika Context7 tersedia, gunakan untuk dokumentasi library.
4. Untuk integrasi Plasma: verifikasi nama service/path/interface/method yang benar-benar dipakai
   versi Plasma di mesin ini atau source Plasma. Perubahan pada API privat Plasma harus dibungkus
   dan gagal dengan aman jika API berubah.
5. Rencanakan dampak: keamanan, privasi, performa, kompatibilitas upstream, integrasi QML/C++,
   test, dokumentasi, dan langkah verifikasi live. Jika ada dua pilihan, pilih yang lebih aman,
   minimal, dan tahan lama.
6. Jika instruksi pengguna ambigu dan keputusan berdampak besar, tanyakan dengan pilihan yang
   jelas. Jangan bertanya untuk hal yang sudah bisa ditentukan dari codebase/docs.

### Integritas data dan sistem pengguna

- **Hentikan island dengan normal** sebelum install/restart:
  `systemctl --user stop 'app-dynamic\x2disland@autostart.service'`.
  Jangan `kill -9`; SIGKILL mencegah `PlasmaSettings` memulihkan setting Plasma saat itu.
  Jika terpaksa crash, start berikutnya atau
  `~/.local/bin/dynamic-island --restore-plasma` akan memulihkan state.
- Jangan menulis/menghapus `~/.config/plasmarc`, `~/.config/plasmanotifyrc`, atau config Plasma
  lain secara langsung sambil island berjalan. Satu-satunya jalur yang sah adalah
  `PlasmaSettings` yang melakukan snapshot → tulis → restore.
- Jangan menghapus/menimpa data pengguna di `~/.config/dynamic-island.conf` atau
  `~/.local/share/dynamic-island/` pada test. Test wajib memakai `QTemporaryDir`/temp path.
- Jangan membocorkan atau mencetak isi data privat: `~/.config/dynamic-island.conf` bisa berisi
  URL iCal rahasia; clipboard, catatan, To-Do, riwayat notifikasi, dan `plasma-state.json`
  adalah data pribadi. Jangan tempel isinya ke output/commit/issue.
- Jangan membaca, menyalin, atau mencetak file secret/kunci di luar repo (misalnya file API key
  atau token). Jangan menambahkan secret ke repo.
- Setiap fitur yang mengirim data keluar komputer wajib: seminimal mungkin datanya, punya
  switch di Settings, terdokumentasi di README (apa yang dikirim, ke siapa, cara mematikan),
  dan tidak aktif tanpa alasan.
- Penulisan file data wajib atomik (`QSaveFile`/setara), permission privat (`0700` folder,
  `0600` file), dan backward-compatible dengan data versi upstream/lama.

### Testing dan tampilan

- Verifikasi sebisa mungkin **offscreen** dan **tanpa layar/pointer/keyboard asli**.
  Test QML memakai `QT_QPA_PLATFORM=offscreen` (sudah diatur CTest).
- Jangan mengambil screenshot layar asli, menggerakkan pointer asli, atau mengirim input asli
  untuk verifikasi. Gunakan test QML offscreen, `systemd-run --user` untuk sesi asli, dan
  introspeksi D-Bus/file.
- Jalankan test di background/lewat user manager agar sesi pengguna tidak terganggu. Di sandbox
  tool yang bukan sesi D-Bus asli, jalankan CTest lewat:
  `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=<repo> ctest --test-dir build --output-on-failure`
- Test `cpp_watchers` membutuhkan session D-Bus asli; `cpp_mpriseeks` memakai
  `dbus-run-session`. Jangan mengubah test agar melewati pengecekan yang sebenarnya.
- Perubahan perilaku wajib disertai test yang **gagal tanpa perubahanmu** dan lulus setelahnya.
  Jangan hanya memperbaiki kode lalu membiarkan test lama.
- Semua test harus lulus sebelum commit/push jika perubahan menyentuh kode. Untuk perubahan
  docs-only, minimal `git diff --check` dan verifikasi path/link.

### Performa, keamanan, dan jangka panjang

Island berjalan **sepanjang hari** di sesi pengguna. Setiap perubahan harus memenuhi bar:

- **Event-driven dulu, polling belakangan.** Timer/poll hanya saat fitur benar-benar aktif dan
  terlihat; hentikan saat fitur dimatikan, panel tertutup, atau aplikasi tersembunyi.
- **Jangan memblokir UI thread.** Operasi I/O, jaringan, parsing berat, dan proses eksternal
  harus async atau di luar render loop. Hindari loop/parsing tak terbatas.
- **Kecil, terukur, bounded.** Batasi ukuran list/history/cache/retensi; jangan menambah alokasi,
  koneksi D-Bus, network request, atau repaint berulang tanpa alasan.
- **Ukur, jangan menebak.** Untuk perubahan animasi/timer/loop, bandingkan pemakaian CPU/memori
  sebelum dan sesudah (mis. `top -p $(pgrep -x dynamic-island)` saat idle, hover, musik).
- **Aman secara default.** Validasi input D-Bus/eksternal, jangan shell interpolation, quote argumen
  `QProcess` dengan benar, jangan buka akses file lebih longgar, jangan menambah port/server.
  Koneksi monitor D-Bus harus read-only untuk aturan yang dipantau.
- **Kompatibel upstream.** Buat perubahan sekecil mungkin; isolasi API privat Plasma di file
  sempit yang sudah ada (`MprisPlayers.qml`, `SoundSource.qml`, watcher terkait); jangan menyebar
  ketergantungan privat ke banyak file. Pecah logika murni ke `qml/logic.js` atau fungsi statis C++
  agar mudah dites.
- **Terintegrasi lengkap, bukan tempelan.** Fitur baru harus lengkap: backend/event → wiring
  `Main.qml` → state/ukuran `logic.js`/`Island.qml` → tampilan `AlertView.qml`/panel → setting
  Prefs + SettingsWindow jika perlu → gating fullscreen/DND/panel terbuka → perilaku stop/start/
  restore Plasma → test C++/QML → dokumentasi.

### Dokumentasi setiap update — wajib

Setiap commit yang mengubah perilaku, arsitektur, keamanan, operasional, atau dokumentasi
**harus** memperbarui [`docs/CHANGELOG.md`](docs/CHANGELOG.md) dengan format yang berlaku.

Peta dokumen yang harus diperbarui sesuai jenis perubahan:

| Jenis perubahan | Dokumen wajib |
|---|---|
| Semua perubahan | `docs/CHANGELOG.md` |
| Fitur/perilaku fork, operasional, pemulihan Plasma, autostart, sinkronisasi upstream | `FORK.md` |
| Alur/arsitektur/komponen baru, integrasi D-Bus/KDE, storage, keamanan, performa | `docs/ARCHITECTURE.md` |
| Aturan/prosedur kerja AI, playbook, perintah verifikasi | `AGENTS.md` dan/atau `docs/AI_WORKFLOW.md` |
| Ringkasan fitur untuk pengguna fork (tetap jujur menyebut asal upstream) | `README.md` (hanya jika relevan) |

Jangan membuat salinan dokumentasi yang saling bertentangan. Setiap dokumen punya pemilik topik
(canonical source) seperti dijelaskan di [`docs/INDEX.md`](docs/INDEX.md).

---

## 4. Alur kerja minimum (ringkas)

```sh
cd /home/raihan/Workspace/coders/plasma-dynamic-island

# 1. Baca docs + cek kondisi
git status -sb
git log --oneline -8
git log --oneline upstream/main..main

# 2. Bangun & test (konfigurasi awal jika belum ada build/)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j"$(nproc)"

# Test penuh lewat user manager (session D-Bus asli):
systemd-run --user --wait --pipe --collect -q \
  -p WorkingDirectory=/home/raihan/Workspace/coders/plasma-dynamic-island \
  ctest --test-dir build --output-on-failure

# Test QML satu file (offscreen, jangan sentuh layar asli):
QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner \
  -input tests/tst_logic.qml -import build

# 3. Install hanya setelah stop normal; start lagi setelah install
systemctl --user stop 'app-dynamic\x2disland@autostart.service'
cmake --install build
systemctl --user start 'app-dynamic\x2disland@autostart.service'

# 4. Verifikasi live tanpa input/layar asli
systemctl --user show 'app-dynamic\x2disland@autostart.service' -p ActiveState,SubState,MainPID --no-pager
journalctl --user --unit='app-dynamic\x2disland@autostart.service' --since '2 minutes ago' -p warning --no-pager
busctl --user list --no-pager | grep -i io.github.alnyz.DynamicIsland
grep -A2 '^\[OSD\]' ~/.config/plasmarc
stat -c '%a %n' ~/.local/share/dynamic-island/plasma-state.json

# 5. Dokumentasi + commit + push fork sendiri
git diff --check
git add <file-yang-diubah>
git commit -m "<type>: <ringkasan>"
git push origin main
```

Catatan lingkungan:

- Shell tool bisa berjalan di user namespace, jadi `systemctl --user`, `busctl --user`, dan
  perintah sesi asli harus lewat `systemd-run --user --wait --pipe --collect -q ...`.
- Unit autostart dibuat `systemd-xdg-autostart-generator`:
  `app-dynamic\x2disland@autostart.service` (quote selalu karena mengandung backslash).
- Mesin pengguna: CachyOS, KDE Plasma 6.8.4 Wayland, Qt 6.12.1, KF 6.33, dua layar
  (`HDMI-A-1` di 0,0 dan `eDP-1` di 0,1080; island dipasang ke layar primer Qt/KDE `eDP-1`).
- Install user-level ke `~/.local/bin/dynamic-island`, desktop entry
  `~/.local/share/applications/dynamic-island.desktop`, aset
  `~/.local/share/dynamic-island/adzan.ogg`, autostart
  `~/.config/autostart/dynamic-island.desktop`.

---

## 5. Definition of Done

Sebuah perubahan belum selesai sampai seluruh poin yang relevan terpenuhi:

- [ ] Sudah membaca docs dan riset API/perilaku sebelum mengedit.
- [ ] Perubahan minimal, fokus, tidak merusak identitas upstream, tidak menyentuh file pengguna.
- [ ] Backend/event, wiring QML, tampilan, setting (jika perlu), gating fullscreen/DND/panel/prayer
      lengkap dan konsisten dengan fitur sejenis.
- [ ] Keamanan: input tervalidasi, tidak ada shell interpolation, file privat atomik, D-Bus
      read-only jika monitor, tidak ada kebocoran data/secret.
- [ ] Performa: event-driven, timer berhenti saat tidak perlu, bounded, tidak memblokir UI,
      tidak menambah repaint/network tanpa alasan; sudah diukur bila relevan.
- [ ] Test baru/update ada, termasuk regresi; test lama tetap lulus 15/15.
- [ ] Build bersih dan binary terinstall jika perubahan runtime.
- [ ] Verifikasi live (stop/install/start, service active, journal bersih, D-Bus sehat,
      `plasmarc [OSD] Enabled=false`, state Plasma `0600`) bila relevan.
- [ ] `docs/CHANGELOG.md` diperbarui; `FORK.md`/`docs/ARCHITECTURE.md`/`README.md` diperbarui
      sesuai tabel dokumentasi.
- [ ] `git diff --check` bersih; status git diketahui; commit satu topik; push hanya ke
      `origin main`; laporkan hasil jujur dalam Bahasa Indonesia.

---

## 6. Batas wewenang

**Boleh dilakukan rutin (tanpa minta izin tiap langkah):**
- Membaca semua source/docs/config lokal yang relevan (kecuali secret).
- Menjalankan build, test offscreen, `systemd-run --user`, introspeksi D-Bus read-only,
  `journalctl --user`, `busctl`, `systemctl --user status/show/stop/start` untuk unit island.
- Mengedit repo, menambah test/docs, commit ke `main`, push ke `origin main`.
- Menghentikan/menjalankan kembali island lewat unit autostart saat install/verifikasi.

**Wajib izin/keputusan eksplisit pengguna:**
- Rebrand total, rename module/binary/D-Bus/config, migrasi identitas.
- Menghapus data pengguna, menghapus/mengubah konfigurasi Plasma di luar mekanisme restore
  aplikasi, uninstall, atau mengubah unit/daemon sistem.
- Push ke upstream, force-push, menulis ke repo lain, menambah dependensi sistem (`pacman`/`sudo`).
- Mengubah kebijakan keamanan/privasi yang menambah data keluar atau melonggarkan permission.

**Dilarang:**
- `kill -9`, menimpa config Plasma langsung, membocorkan secret/data pribadi, memalsukan hasil test,
  menambah telemetry, memakai layar/pointer/keyboard asli untuk test, atau push ke upstream tanpa
  diminta.

---

## 7. Peta dokumen

| Dokumen | Isi |
|---|---|
| [`AGENTS.md`](AGENTS.md) | Kontrak wajib AI (file ini) |
| [`docs/INDEX.md`](docs/INDEX.md) | Peta baca, canonical owner tiap topik, ringkasan cepat |
| [`docs/AI_WORKFLOW.md`](docs/AI_WORKFLOW.md) | Prosedur riset, playbook fitur, standar engineering, verifikasi, DoD detail |
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | Arsitektur runtime, alur data/alert, D-Bus/Plasma, storage, network, test |
| [`docs/CHANGELOG.md`](docs/CHANGELOG.md) | Log setiap update fork + template entri wajib |
| [`FORK.md`](FORK.md) | Sejarah/batas fork, build/install, status mesin, keamanan, sinkronisasi upstream, recovery |
| [`README.md`](README.md) | Dokumentasi pengguna fork: fitur, build/install, pemulihan Plasma, privasi, atribusi upstream & lisensi |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | Konvensi upstream (tetap berlaku untuk gaya kode/commit) |
| [`CLAUDE.md`](CLAUDE.md), [`GEMINI.md`](GEMINI.md), [`.github/copilot-instructions.md`](.github/copilot-instructions.md) | Pointer ringkas ke dokumen ini untuk AI tool masing-masing |

Jika ragu antara cepat vs benar: pilih benar, aman, terukur, dan terdokumentasi.
