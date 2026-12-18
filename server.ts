import express from 'express';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { createServer as createViteServer } from 'vite';
import { decryptUpdBuffer, generateSyntheticUpd } from './src/lib/rx3dec.ts';
import {
  applyRbpPatches,
  generateSyntheticStockRbp,
  PATCHED_RBP_MD5,
  STOCK_RBP_MD5,
} from './src/lib/rbpPatch.ts';

const PORT = 3000;
const ROOT = process.cwd();

interface DocEntry {
  slug: string;
  title: string;
  relPath: string;
  category: 'Overview' | 'Subsystem' | 'Reference';
}

const DOC_MANIFEST: DocEntry[] = [
  { slug: 'readme', title: 'README — Project Overview', relPath: 'README.md', category: 'Overview' },
  { slug: 'tutorial', title: 'TUTORIAL — Zero to rekordbox', relPath: 'TUTORIAL.md', category: 'Overview' },
  { slug: 'notice', title: 'NOTICE — Legal & Credits', relPath: 'NOTICE.md', category: 'Overview' },
  { slug: '00-overview', title: '00 — Architecture Overview', relPath: 'docs/00-overview.md', category: 'Subsystem' },
  { slug: '01-firmware-extraction', title: '01 — Firmware Extraction (.UPD)', relPath: 'docs/01-firmware-extraction.md', category: 'Subsystem' },
  { slug: '02-hardware', title: '02 — Hardware & Chroot', relPath: 'docs/02-hardware.md', category: 'Subsystem' },
  { slug: '03-display', title: '03 — Display & DirectFB Rotation', relPath: 'docs/03-display.md', category: 'Subsystem' },
  { slug: '04-touchscreen', title: '04 — Touchscreen (ILI2117 -> tsc2007)', relPath: 'docs/04-touchscreen.md', category: 'Subsystem' },
  { slug: '05-controls', title: '05 — Controls & MIDI Mapping', relPath: 'docs/05-controls.md', category: 'Subsystem' },
  { slug: '06-usb', title: '06 — USB & DeviceSQL Library', relPath: 'docs/06-usb.md', category: 'Subsystem' },
  { slug: '07-audio', title: '07 — Audio (4-ch JP11 & ALSA)', relPath: 'docs/07-audio.md', category: 'Subsystem' },
  { slug: '08-effects', title: '08 — Beat FX & Sound Color FX', relPath: 'docs/08-effects.md', category: 'Subsystem' },
  { slug: '09-runtime-launcher', title: '09 — Runtime & Launcher', relPath: 'docs/09-runtime-launcher.md', category: 'Subsystem' },
  { slug: '10-memory-map', title: '10 — Memory Map & Globals', relPath: 'docs/10-memory-map.md', category: 'Reference' },
  { slug: '11-troubleshooting', title: '11 — Troubleshooting Matrix', relPath: 'docs/11-troubleshooting.md', category: 'Reference' },
  { slug: '12-prime4', title: '12 — Denon Prime 4 (JC11)', relPath: 'docs/12-prime4.md', category: 'Subsystem' },
  { slug: '13-install-prime4-enginex', title: '13 — Prime 4 EngineX Dual OS Install Guide (PL)', relPath: 'docs/13-install-prime4-enginex.md', category: 'Overview' },
];

async function startServer() {
  const app = express();

  app.get('/api/health', (_req, res) => {
    res.json({ ok: true, service: 'dualboot-engine-prime4-workbench', port: PORT });
  });

  // List documentation entries
  app.get('/api/docs', (_req, res) => {
    const available = DOC_MANIFEST.filter((d) => fs.existsSync(path.join(ROOT, d.relPath)));
    res.json({ docs: available });
  });

  // Fetch a single markdown document
  app.get('/api/docs/:slug', (req, res) => {
    const doc = DOC_MANIFEST.find((d) => d.slug === req.params.slug);
    if (!doc) {
      res.status(404).json({ error: 'Document not found' });
      return;
    }
    const fullPath = path.join(ROOT, doc.relPath);
    if (!fs.existsSync(fullPath)) {
      res.status(404).json({ error: 'Document file missing on disk' });
      return;
    }
    const content = fs.readFileSync(fullPath, 'utf8');
    res.json({ ...doc, content });
  });

  // rx3dec: Decrypt .UPD binary stream (AES-256-CBC per 512-byte sector)
  app.post(
    '/api/rx3dec/decrypt',
    express.raw({ type: 'application/octet-stream', limit: '100mb' }),
    (req, res) => {
      const input = Buffer.isBuffer(req.body) ? req.body : Buffer.alloc(0);
      if (input.length === 0) {
        res.status(400).json({ error: 'Empty .UPD payload received.' });
        return;
      }

      const keyB64 = req.header('x-key-b64') || '';
      const keyfile = keyB64 ? Buffer.from(keyB64, 'base64') : Buffer.alloc(0);
      if (keyfile.length === 0) {
        res.status(400).json({ error: 'No key provided. Supply aes256.key text or file.' });
        return;
      }

      const result = decryptUpdBuffer(input, keyfile);
      if (!result.ok || !result.outputData) {
        res.status(422).json({
          ok: false,
          error: result.error,
          keyPreview: result.keyPreview,
          keyLengthUsed: result.keyLengthUsed,
          trailerHex: result.trailerHex,
          trailerLabel: result.trailerLabel,
          trailerCrcHex: result.trailerCrcHex,
        });
        return;
      }

      const wantDownload = req.query.download === '1';
      res.setHeader('X-Rx3-Key-Preview', result.keyPreview);
      res.setHeader('X-Rx3-Key-Length', String(result.keyLengthUsed));
      res.setHeader('X-Rx3-Body-Bytes', String(result.bodyBytes));
      res.setHeader('X-Rx3-Sectors', String(result.sectorCount));
      res.setHeader('X-Rx3-Trailer-Hex', result.trailerHex);
      res.setHeader('X-Rx3-Trailer-Label', result.trailerLabel);
      res.setHeader('X-Rx3-Trailer-Crc', result.trailerCrcHex);
      res.setHeader('X-Rx3-Iso-Cd001', String(result.isoCd001Found));
      res.setHeader('X-Rx3-Volume-Id', result.isoVolumeId);
      res.setHeader('X-Rx3-Md5', result.outputMd5);

      if (wantDownload) {
        res.setHeader('Content-Type', 'application/octet-stream');
        res.setHeader('Content-Disposition', 'attachment; filename="XDJRX3.iso"');
        res.send(result.outputData);
        return;
      }

      res.json({
        ok: true,
        keyPreview: result.keyPreview,
        keyLengthUsed: result.keyLengthUsed,
        bodyBytes: result.bodyBytes,
        sectorCount: result.sectorCount,
        trailerHex: result.trailerHex,
        trailerLabel: result.trailerLabel,
        trailerCrcHex: result.trailerCrcHex,
        isoCd001Found: result.isoCd001Found,
        isoVolumeId: result.isoVolumeId,
        outputMd5: result.outputMd5,
      });
    },
  );

  // rx3dec: Synthetic .UPD encrypt + decrypt roundtrip test
  app.post('/api/rx3dec/synthetic', express.json(), (req, res) => {
    const keyText =
      typeof req.body?.keyText === 'string' && req.body.keyText.length > 0
        ? req.body.keyText
        : 'DUALBOOT_SYNTHETIC_TEST_KEY_31B';
    const volumeId =
      typeof req.body?.volumeId === 'string' && req.body.volumeId.length > 0
        ? req.body.volumeId
        : 'UsbAuto';

    const upd = generateSyntheticUpd(keyText, volumeId);
    const decrypted = decryptUpdBuffer(upd, Buffer.from(keyText, 'utf8'));

    res.json({
      ok: decrypted.ok,
      updSize: upd.length,
      updBase64: upd.toString('base64'),
      result: {
        keyPreview: decrypted.keyPreview,
        keyLengthUsed: decrypted.keyLengthUsed,
        bodyBytes: decrypted.bodyBytes,
        sectorCount: decrypted.sectorCount,
        trailerHex: decrypted.trailerHex,
        trailerLabel: decrypted.trailerLabel,
        trailerCrcHex: decrypted.trailerCrcHex,
        isoCd001Found: decrypted.isoCd001Found,
        isoVolumeId: decrypted.isoVolumeId,
        outputMd5: decrypted.outputMd5,
      },
    });
  });

  // rbp_patch: Check or patch an ARM32 rbp ELF binary
  app.post(
    '/api/rbp/process',
    express.raw({ type: 'application/octet-stream', limit: '50mb' }),
    (req, res) => {
      const input = Buffer.isBuffer(req.body) ? req.body : Buffer.alloc(0);
      if (input.length === 0) {
        res.status(400).json({ error: 'Empty rbp binary payload received.' });
        return;
      }

      const mode = req.query.mode === 'check' ? 'check' : 'patch';
      const checkOnly = mode === 'check';
      const wantDownload = req.query.download === '1';

      const inputMd5 = crypto.createHash('md5').update(input).digest('hex');
      const result = applyRbpPatches(input, checkOnly);
      const outputMd5 = result.outputData
        ? crypto.createHash('md5').update(result.outputData).digest('hex')
        : inputMd5;

      if (wantDownload) {
        if (!result.ok || !result.outputData) {
          res.status(422).json({
            ...result,
            ok: false,
            error: result.error || 'Patching failed',
            inputMd5,
            outputData: undefined,
          });
          return;
        }
        res.setHeader('Content-Type', 'application/octet-stream');
        res.setHeader('Content-Disposition', 'attachment; filename="rbp-audio"');
        res.setHeader('X-Rbp-Input-Md5', inputMd5);
        res.setHeader('X-Rbp-Output-Md5', outputMd5);
        res.setHeader('X-Rbp-Applied', String(result.applied));
        res.setHeader('X-Rbp-Already', String(result.already));
        res.send(Buffer.from(result.outputData));
        return;
      }

      res.json({
        ...result,
        outputData: undefined,
        inputMd5,
        outputMd5,
        matchesOfficialStockMd5: inputMd5 === STOCK_RBP_MD5,
        matchesOfficialPatchedMd5: outputMd5 === PATCHED_RBP_MD5,
      });
    },
  );

  // rbp_patch: Generate a synthetic stock rbp ELF stub for end-to-end verification
  app.get('/api/rbp/synthetic', (_req, res) => {
    const stock = generateSyntheticStockRbp();
    res.setHeader('Content-Type', 'application/octet-stream');
    res.setHeader('Content-Disposition', 'attachment; filename="synthetic-stock-rbp"');
    res.send(Buffer.from(stock));
  });

  if (process.env.NODE_ENV === 'production') {
    const distDir = path.join(ROOT, 'dist');
    app.use(express.static(distDir));
    app.get('*', (_req, res) => {
      res.sendFile(path.join(distDir, 'index.html'));
    });
  } else {
    const vite = await createViteServer({
      server: { middlewareMode: true, host: '0.0.0.0', port: PORT },
      appType: 'spa',
    });
    app.use(vite.middlewares);
  }

  app.listen(PORT, '0.0.0.0', () => {
    console.log(`DualBoot Engine Prime4 Workbench listening on http://0.0.0.0:${PORT}`);
  });
}

startServer().catch((err) => {
  console.error('Failed to start server:', err);
  process.exit(1);
});
