import path from 'node:path';
import { ALLOWED_EXTENSIONS, REVIEW_STATUSES } from './config.js';

export class ValidationError extends Error {
  constructor(message, status = 400) {
    super(message);
    this.name = 'ValidationError';
    this.status = status;
  }
}

export function sanitizeFilename(rawName) {
  const base = path.basename(String(rawName ?? '').replaceAll('\\', '/')).trim();
  if (!base || base === '.' || base === '..') {
    return 'submission.cpp';
  }
  const cleaned = base.replace(/[^\w.\-()+ ]/g, '_').slice(0, 120);
  return cleaned || 'submission.cpp';
}

export function validateSourceFilename(filename) {
  const safe = sanitizeFilename(filename);
  const ext = path.extname(safe).toLowerCase();
  if (!ALLOWED_EXTENSIONS.has(ext)) {
    throw new ValidationError(
      `Unsupported file extension "${ext || '(none)'}" for "${safe}". ` +
        `Allowed: ${Array.from(ALLOWED_EXTENSIONS).join(', ')}.`
    );
  }
  return safe;
}

export function validateAssignmentPayload(body) {
  const title = typeof body?.title === 'string' ? body.title.trim() : '';
  const description =
    typeof body?.description === 'string' ? body.description.trim() : '';
  if (!title) {
    throw new ValidationError('Assignment title is required.');
  }
  if (title.length > 160) {
    throw new ValidationError('Assignment title must be 160 characters or fewer.');
  }
  if (description.length > 2000) {
    throw new ValidationError('Assignment description must be 2000 characters or fewer.');
  }
  return { title, description };
}

export function validateRunParameters(body = {}) {
  const k = body.k === undefined || body.k === null || body.k === '' ? 5 : Number(body.k);
  const rawWindow = body.window ?? body.windowSize;
  const windowSize =
    rawWindow === undefined || rawWindow === null || rawWindow === ''
      ? 4
      : Number(rawWindow);
  const threshold =
    body.threshold === undefined || body.threshold === null || body.threshold === ''
      ? 0.6
      : Number(body.threshold);
  const topK =
    body.topK === undefined || body.topK === null || body.topK === ''
      ? 25
      : Number(body.topK);

  if (!Number.isInteger(k) || k < 3 || k > 15) {
    throw new ValidationError('k must be an integer from 3 to 15.');
  }
  if (!Number.isInteger(windowSize) || windowSize < 1 || windowSize > 20) {
    throw new ValidationError('window must be an integer from 1 to 20.');
  }
  if (!Number.isFinite(threshold) || threshold < 0 || threshold > 1) {
    throw new ValidationError('threshold must be a number from 0 to 1.');
  }
  if (!Number.isInteger(topK) || topK < 1 || topK > 100) {
    throw new ValidationError('topK must be an integer from 1 to 100.');
  }

  return {
    k,
    window: windowSize,
    threshold: Math.round(threshold * 1_000_000) / 1_000_000,
    topK,
  };
}

export function validateReviewPayload(body = {}) {
  const status = typeof body.status === 'string' ? body.status.trim() : '';
  if (!REVIEW_STATUSES.has(status)) {
    throw new ValidationError(
      `Invalid review status "${status}". Allowed: ${Array.from(REVIEW_STATUSES).join(', ')}.`
    );
  }
  const reviewerName =
    typeof body.reviewerName === 'string' ? body.reviewerName.trim().slice(0, 120) : '';
  const notes = typeof body.notes === 'string' ? body.notes.trim().slice(0, 4000) : '';
  return { status, reviewerName, notes };
}
