import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

export const PROJECT_ROOT = path.resolve(__dirname, '..', '..');
export const SERVER_ROOT = path.resolve(__dirname, '..');

export const DISCLAIMER =
  'Similarity scores are evidence for human review. A high score flags a ' +
  'submission pair for inspection and does not by itself establish plagiarism.';

export const ALLOWED_EXTENSIONS = new Set([
  '.cpp',
  '.cc',
  '.cxx',
  '.c',
  '.hpp',
  '.hh',
  '.hxx',
  '.h',
  '.ipp',
  '.tpp',
]);

export const REVIEW_STATUSES = new Set([
  'pending_review',
  'needs_followup',
  'cleared',
  'escalated',
]);

export function defaultDetectorPath() {
  const binary = process.platform === 'win32' ? 'detector.exe' : 'detector';
  return path.join(PROJECT_ROOT, 'detection-engine', 'build', binary);
}

export function loadConfig(overrides = {}) {
  return {
    port: Number(overrides.port ?? process.env.PORT ?? 3000),
    host: overrides.host ?? process.env.HOST ?? '127.0.0.1',
    dbPath:
      overrides.dbPath ??
      process.env.DB_PATH ??
      path.join(SERVER_ROOT, 'data', 'plagiarism.sqlite'),
    detectorPath:
      overrides.detectorPath ??
      process.env.DETECTOR_PATH ??
      defaultDetectorPath(),
    samplesDir:
      overrides.samplesDir ?? path.join(PROJECT_ROOT, 'samples'),
    publicDir:
      overrides.publicDir ?? path.join(SERVER_ROOT, 'public'),
    maxUploadBytes: Number(
      overrides.maxUploadBytes ?? process.env.MAX_UPLOAD_BYTES ?? 2_000_000
    ),
    maxSubmissions: Number(
      overrides.maxSubmissions ?? process.env.MAX_SUBMISSIONS ?? 100
    ),
    engineTimeoutMs: Number(
      overrides.engineTimeoutMs ?? process.env.ENGINE_TIMEOUT_MS ?? 30_000
    ),
  };
}
