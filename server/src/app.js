import fs from 'node:fs/promises';
import path from 'node:path';
import express from 'express';
import multer from 'multer';
import { DISCLAIMER } from './config.js';
import { checkEngineBinary, runCppEngine } from './engineClient.js';
import {
  ValidationError,
  validateAssignmentPayload,
  validateReviewPayload,
  validateRunParameters,
  validateSourceFilename,
} from './validation.js';

export function createApp({ config, db, engineRunner = runCppEngine }) {
  const app = express();
  app.disable('x-powered-by');
  app.use(express.json({ limit: '10mb' }));

  const upload = multer({
    storage: multer.memoryStorage(),
    limits: {
      fileSize: config.maxUploadBytes,
      files: config.maxSubmissions,
    },
  });

  app.get('/api/health', async (_req, res) => {
    const engine = await checkEngineBinary(config.detectorPath);
    res.json({
      ok: true,
      nodeVersion: process.version,
      database: 'sqlite (node:sqlite)',
      engine,
      disclaimer: DISCLAIMER,
    });
  });

  app.get('/api/assignments', (_req, res) => {
    res.json({ assignments: db.listAssignments() });
  });

  app.post('/api/assignments', (req, res) => {
    const payload = validateAssignmentPayload(req.body);
    const assignment = db.createAssignment(payload);
    res.status(201).json({ assignment });
  });

  app.get('/api/assignments/:id', (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }
    const submissions = db.listSubmissions(assignment.id);
    const runs = db.listRuns(assignment.id);
    res.json({ assignment, submissions, runs });
  });

  app.delete('/api/assignments/:id', (req, res) => {
    const deleted = db.deleteAssignment(req.params.id);
    if (!deleted) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }
    res.json({ ok: true });
  });

  app.get('/api/assignments/:id/submissions', (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }
    const submissions = db.listSubmissions(assignment.id);
    res.json({ submissions });
  });

  app.post('/api/assignments/:id/submissions', (req, res, next) => {
    const contentType = req.headers['content-type'] ?? '';
    if (contentType.includes('multipart/form-data')) {
      return upload.array('files', config.maxSubmissions)(req, res, next);
    }
    return next();
  }, (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }

    const existingCount = assignment.submissionCount;
    let incoming = [];

    if (Array.isArray(req.files) && req.files.length > 0) {
      const studentName =
        typeof req.body?.studentName === 'string'
          ? req.body.studentName.trim().slice(0, 120)
          : '';
      incoming = req.files.map((file) => {
        const filename = validateSourceFilename(file.originalname);
        const source = file.buffer.toString('utf8');
        if (!source.trim()) {
          throw new ValidationError(`File "${filename}" is empty.`);
        }
        return { filename, studentName, source };
      });
    } else if (Array.isArray(req.body?.submissions) && req.body.submissions.length > 0) {
      incoming = req.body.submissions.map((item, idx) => {
        if (!item || typeof item !== 'object') {
          throw new ValidationError(`Submission at index ${idx} must be an object.`);
        }
        const filename = validateSourceFilename(item.filename ?? `submission_${idx + 1}.cpp`);
        const source = typeof item.source === 'string' ? item.source : '';
        if (!source.trim()) {
          throw new ValidationError(`Submission "${filename}" source cannot be empty.`);
        }
        if (Buffer.byteLength(source, 'utf8') > config.maxUploadBytes) {
          throw new ValidationError(
            `Submission "${filename}" exceeds maximum size (${config.maxUploadBytes} bytes).`
          );
        }
        const studentName =
          typeof item.studentName === 'string' ? item.studentName.trim().slice(0, 120) : '';
        return { filename, studentName, source };
      });
    } else {
      throw new ValidationError(
        'Provide one or more files in multipart field "files" or a non-empty JSON "submissions" array.'
      );
    }

    if (existingCount + incoming.length > config.maxSubmissions) {
      throw new ValidationError(
        `An assignment can contain at most ${config.maxSubmissions} submissions (currently ${existingCount}).`
      );
    }

    const created = db.addSubmissions(assignment.id, incoming);
    res.status(201).json({ submissions: created });
  });

  app.post('/api/assignments/:id/load-samples', async (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }
    const entries = await fs.readdir(config.samplesDir, { withFileTypes: true }).catch(() => []);
    const cppFiles = entries
      .filter((entry) => entry.isFile())
      .map((entry) => entry.name)
      .filter((name) => name.endsWith('.cpp'))
      .sort();

    if (cppFiles.length === 0) {
      return res.status(404).json({ error: 'No sample .cpp files found.' });
    }

    if (assignment.submissionCount + cppFiles.length > config.maxSubmissions) {
      throw new ValidationError(
        `Adding ${cppFiles.length} samples exceeds the maximum of ${config.maxSubmissions} submissions.`
      );
    }

    const items = [];
    for (const file of cppFiles) {
      const source = await fs.readFile(path.join(config.samplesDir, file), 'utf8');
      items.push({
        filename: file,
        studentName: file.replace(/\.cpp$/i, '').replace(/[_-]+/g, ' '),
        source,
      });
    }

    const created = db.addSubmissions(assignment.id, items);
    res.status(201).json({ submissions: created });
  });

  app.get('/api/submissions/:id', (req, res) => {
    const submission = db.getSubmission(req.params.id, { includeSource: true });
    if (!submission) {
      return res.status(404).json({ error: 'Submission not found.' });
    }
    res.json({ submission });
  });

  app.delete('/api/submissions/:id', (req, res) => {
    const deleted = db.deleteSubmission(req.params.id);
    if (!deleted) {
      return res.status(404).json({ error: 'Submission not found.' });
    }
    res.json({ ok: true });
  });

  app.get('/api/assignments/:id/runs', (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }
    res.json({ runs: db.listRuns(assignment.id) });
  });

  app.post('/api/assignments/:id/runs', async (req, res) => {
    const assignment = db.getAssignment(req.params.id);
    if (!assignment) {
      return res.status(404).json({ error: 'Assignment not found.' });
    }

    const params = validateRunParameters(req.body);
    const submissions = db.listSubmissions(assignment.id, { includeSource: true });
    if (submissions.length < 2) {
      throw new ValidationError(
        'Upload at least 2 submissions before running similarity analysis.'
      );
    }

    const runId = db.createRunRecord(assignment.id, params);
    const engineRequest = {
      k: params.k,
      window: params.window,
      threshold: params.threshold,
      topK: params.topK,
      submissions: submissions.map((s) => ({
        id: s.id,
        filename: s.filename,
        source: s.source,
      })),
    };

    try {
      const report = await engineRunner({
        detectorPath: config.detectorPath,
        payload: engineRequest,
        timeoutMs: config.engineTimeoutMs,
      });
      const savedRun = db.saveRunReport(runId, report);
      res.status(201).json({ run: savedRun });
    } catch (error) {
      db.failRunRecord(runId, error.message);
      throw error;
    }
  });

  app.get('/api/runs/:runId', (req, res) => {
    const includeFingerprints = req.query.fingerprints === '1';
    const run = db.getRunDetails(req.params.runId, { includeFingerprints });
    if (!run) {
      return res.status(404).json({ error: 'Analysis run not found.' });
    }
    res.json({ run });
  });

  app.get('/api/runs/:runId/matches/:matchId', (req, res) => {
    const match = db.getMatch(req.params.runId, req.params.matchId);
    if (!match) {
      return res.status(404).json({ error: 'Match not found.' });
    }
    const left = db.getSubmission(match.leftSubmissionId, { includeSource: true });
    const right = db.getSubmission(match.rightSubmissionId, { includeSource: true });
    res.json({
      match,
      leftSubmission: left,
      rightSubmission: right,
      disclaimer: DISCLAIMER,
    });
  });

  app.patch('/api/runs/:runId/matches/:matchId/review', (req, res) => {
    const review = validateReviewPayload(req.body);
    const updated = db.updateMatchReview(req.params.runId, req.params.matchId, review);
    if (!updated) {
      return res.status(404).json({ error: 'Match not found.' });
    }
    res.json({ match: updated, disclaimer: DISCLAIMER });
  });

  app.get('/api/runs/:runId/export', (req, res) => {
    const run = db.getRunDetails(req.params.runId, { includeFingerprints: true });
    if (!run) {
      return res.status(404).json({ error: 'Analysis run not found.' });
    }
    const assignment = db.getAssignment(run.assignmentId);
    res.setHeader(
      'Content-Disposition',
      `attachment; filename="similarity-report-${run.id.slice(0, 8)}.json"`
    );
    res.json({
      exportedAt: new Date().toISOString(),
      disclaimer: DISCLAIMER,
      assignment,
      run,
    });
  });

  // Static dashboard assets
  app.use(express.static(config.publicDir));
  app.get('/{*splat}', (req, res, next) => {
    if (req.path.startsWith('/api/')) {
      return res.status(404).json({ error: 'API route not found.' });
    }
    return res.sendFile(path.join(config.publicDir, 'index.html'), (err) => {
      if (err) next(err);
    });
  });

  app.use((err, _req, res, _next) => {
    if (err instanceof multer.MulterError) {
      return res.status(400).json({ error: err.message });
    }
    const status = Number(err?.status ?? 500);
    const message =
      status >= 500 && status !== 502 && status !== 503
        ? 'Internal server error.'
        : err.message || 'Request failed.';
    if (status >= 500 && status !== 502 && status !== 503 && process.env.NODE_ENV !== 'test') {
      console.error('[server error]', err);
    }
    res.status(status).json({
      error: message,
      disclaimer: DISCLAIMER,
    });
  });

  return app;
}
