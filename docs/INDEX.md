# Peta Dokumentasi

Repository ini adalah fork pribadi `ReyyIchiro/plasma-dynamic-island` dari upstream
`Alnyz/dynamic-island`. Semua AI agent wajib mulai dari [`AGENTS.md`](../AGENTS.md).

## Urutan baca untuk AI baru

1. [`AGENTS.md`](../AGENTS.md) — kontrak wajib, aturan keras, batas wewenang, Definition of Done.
2. `docs/INDEX.md` (file ini) — peta dokumen dan canonical owner.
3. [`docs/AI_WORKFLOW.md`](AI_WORKFLOW.md) — prosedur research-first, alur kerja, playbook,
   standar keamanan/performa/integrasi, resep verifikasi live.
4. [`docs/ARCHITECTURE.md`](ARCHITECTURE.md) — cara sistem bekerja: startup/shutdown, QML/C++,
   alert pipeline, D-Bus/Plasma/KWin, storage, network, test.
5. [`docs/CHANGELOG.md`](CHANGELOG.md) — format log perubahan yang wajib diisi setiap update.
6. [`FORK.md`](../FORK.md) — ringkasan perubahan fork, operasional mesin ini, keamanan,
   sinkronisasi upstream, recovery/uninstall.
7. Source + test yang relevan. Jangan mengedit sebelum memahami alurnya.

## Canonical owner (hindari dokumentasi ganda yang bertentangan)

| Topik | Dokumen canonical | Catatan |
|---|---|---|
| Kontrak/aturan AI, batas wewenang, DoD | [`AGENTS.md`](../AGENTS.md) | Ringkas dan tegas; detail menaut ke bawah |
| Prosedur kerja AI, playbook, standar engineering | [`docs/AI_WORKFLOW.md`](AI_WORKFLOW.md) | Langkah riset, implementasi, test, live verify |
| Arsitektur teknis & alur runtime | [`docs/ARCHITECTURE.md`](ARCHITECTURE.md) | Perbarui jika komponen/alur/integrasi/storage berubah |
| Riwayat perubahan fork | [`docs/CHANGELOG.md`](CHANGELOG.md) | **Wajib diisi setiap update** |
| Sejarah fork, status laptop, install/autostart, keamanan operasional, sync upstream, recovery | [`FORK.md`](../FORK.md) | Dokumen operasional utama pemilik fork |
| Fitur untuk pengguna (fork; atribusi upstream dan lisensi wajib jelas) | [`README.md`](../README.md) | Tulis untuk pengguna; jangan masukkan detail internal AI; jangan klaim kode asli sebagai milik fork |
| Pointer AI tool lain | [`CLAUDE.md`](../CLAUDE.md), [`GEMINI.md`](../GEMINI.md), [`.github/copilot-instructions.md`](../.github/copilot-instructions.md) | Hanya menaut ke `AGENTS.md` dan dokumen ini; jangan menaruh aturan baru di sini |
| Cara kontribusi upstream | [`CONTRIBUTING.md`](../CONTRIBUTING.md) | Konvensi commit/gaya kode tetap berlaku |

## Aturan pembaruan dokumen

Setiap commit harus memperbarui [`docs/CHANGELOG.md`](CHANGELOG.md). Selain itu:

- Perubahan perilaku fork, operasional, keamanan, autostart, pemulihan Plasma, atau sinkronisasi
  upstream → perbarui [`FORK.md`](../FORK.md).
- Perubahan alur/komponen baru, D-Bus/Plasma/KWin, penyimpanan, jaringan, performa, test arsitektur
  → perbarui [`docs/ARCHITECTURE.md`](ARCHITECTURE.md).
- Perubahan aturan/prosedur AI, perintah verifikasi, atau playbook → perbarui
  [`AGENTS.md`](../AGENTS.md) dan/atau [`docs/AI_WORKFLOW.md`](AI_WORKFLOW.md).
- Perubahan fitur yang terlihat pengguna dan perlu disebut di dokumentasi umum → perbarui
  [`README.md`](../README.md) seperlunya.

Jika suatu fakta berubah di lebih dari satu dokumen, perbarui semuanya dalam commit yang sama.

## Ringkasan cepat (untuk sesi singkat)

- Repo fork: `ReyyIchiro/plasma-dynamic-island`; push hanya ke `origin main`; `upstream` hanya
  untuk fetch. Jangan pernah push ke upstream.
- Identitas aplikasi tetap upstream: binary `dynamic-island`, QML `Island`, D-Bus
  `io.github.alnyz.DynamicIsland`, config/data `dynamic-island`.
- **Riset dulu** (docs + source + header/dokumentasi resmi/Context7 + introspeksi runtime),
  baru edit. Jangan berasumsi soal API library/Plasma.
- Test offscreen: `systemd-run --user --wait --pipe --collect -q -p WorkingDirectory=<repo> ctest --test-dir build --output-on-failure`
  (target 16/16 lulus). Jangan pakai layar/pointer/keyboard asli.
- Install/restart hanya dengan stop normal:
  `systemctl --user stop 'app-dynamic\x2disland@autostart.service'`,
  `cmake --install build`, lalu start lagi. Jangan `kill -9`.
- Jangan menulis config Plasma langsung; semua lewat `PlasmaSettings` (snapshot → ubah → restore).
  Data privat wajib permission `0700`/`0600`, tulis atomik `QSaveFile`.
- Island jalan sepanjang hari: event-driven, timer hanya saat aktif/terlihat, bounded, tidak
  memblokir UI, ukur CPU/memori bila menambah animasi/timer/loop.
- Integrasi lengkap: event/backend → `Main.qml` → gate (settings/fullscreen/DND/panel/prayer) →
  `Island.qml`/`logic.js` → `AlertView.qml`/panel → Prefs + SettingsWindow → test C++/QML →
  dokumentasi.
- Setiap update **wajib** menambah entri di [`docs/CHANGELOG.md`](CHANGELOG.md), plus dokumen
  terkait sesuai tabel di atas.
