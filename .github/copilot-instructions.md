# Copilot instructions

Aturan wajib untuk GitHub Copilot dan AI agent lain di repository ini ada di
[`AGENTS.md`](../AGENTS.md).

Baca berurutan sebelum mengubah file apa pun:

1. [`AGENTS.md`](../AGENTS.md) — kontrak wajib, aturan keras, batas wewenang, Definition of Done.
2. [`docs/INDEX.md`](../docs/INDEX.md) — peta dokumen dan canonical owner tiap topik.
3. [`docs/AI_WORKFLOW.md`](../docs/AI_WORKFLOW.md) — prosedur riset-first, playbook, verifikasi.
4. [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md) — arsitektur runtime dan integrasi.
5. [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) — wajib diperbarui setiap commit.
6. [`FORK.md`](../FORK.md) — operasional fork, keamanan, pemulihan Plasma, sinkronisasi upstream.

Ringkasan: repo fork `ReyyIchiro/plasma-dynamic-island`; push hanya ke `origin main`; jangan
push ke upstream; riset dulu sebelum edit; test offscreen via
`systemd-run --user ... ctest --test-dir build --output-on-failure` (15/15); stop island normal
sebelum install; jangan menyentuh layar/pointer/keyboard asli; dokumentasikan setiap update.
