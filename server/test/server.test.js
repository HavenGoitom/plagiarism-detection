import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { after, before, describe, it } from 'node:test';
import { createApp } from '../src/app.js';
import { DISCLAIMER, loadConfig } from '../src/config.js';
import { createDatabase } from '../src/db.js';
import { runCppEngine } from '../src/engineClient.js';

async function startTestServer(options = {}) {
  const config = loadConfig({
    dbPath: ':memory:',
    detectorPath: options.detectorPath ?? path.join(os.tmpdir(), 'nonexistent-detector-bin'),
    ...options.configOverrides,
  });
  const db = createDatabase(':memory:');
  const app = createApp({
    config,
    db,
    engineRunner: options.engineRunner,
  });

  const server = await new Promise((resolve) => {
    const s = app.listen(0, '127.0.0.1', () => resolve(s));
  });
  const address = server.address();
  const baseUrl = `http://127.0.0.1:${address.port}`;

  return {
    baseUrl,
    db,
    config,
    async close() {
      await new Promise((resolve) => server.close(resolve));
      db.close();
    },
  };
}

describe('Plagiarism Review Server API', () => {
  let tmpDir;
  let mockEngineScript;

  before(async () => {
    tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'scpde-test-'));
    mockEngineScript = path.join(tmpDir, 'mock-detector.mjs');
    // Test double implementing the exact --input / --output CLI contract of detection-engine.
    await fs.writeFile(
      mockEngineScript,
      `import fs from 'node:fs';
const args = process.argv.slice(2);
const inputPath = args[args.indexOf('--input') + 1];
const outputPath = args[args.indexOf('--output') + 1];
const req = JSON.parse(fs.readFileSync(inputPath, 'utf8'));
const subs = req.submissions;
const report = {
  ok: true,
  engineVersion: '1.0.0-contract-double',
  disclaimer: ${JSON.stringify(DISCLAIMER)},
  scoringNote: 'Weighted Jaccard over winnowed Rabin-Karp k-gram fingerprints.',
  algorithms: {
    tokenization: 'comment-removal-and-identifier-normalization',
    kgrams: 'rabin-karp-mod-2^64',
    fingerprints: 'winnowing-monotonic-deque',
    retrieval: 'inverted-index',
    scoring: 'weighted-jaccard-idf',
    clustering: 'adjacency-list-bfs-checked-by-dfs',
    ranking: 'binary-heap',
  },
  parameters: { k: req.k, window: req.window, threshold: req.threshold, topK: req.topK },
  summary: {
    comparisons: 1,
    reportedMatches: 1,
    flaggedCount: 1,
    clusterCount: 1,
    maxSimilarity: 0.92,
  },
  documents: subs.map((s) => ({
    submissionId: s.id,
    filename: s.filename,
    tokenCount: 40,
    kgramCount: 36,
    fingerprintCount: 12,
    fingerprintsTruncated: false,
    note: '',
    fingerprints: [{ hash: '0123456789abcdef', startLine: 1, endLine: 3 }],
  })),
  matches: [
    {
      rank: 1,
      leftSubmissionId: subs[0].id,
      rightSubmissionId: subs[1].id,
      leftFilename: subs[0].filename,
      rightFilename: subs[1].filename,
      similarity: 0.92,
      unweightedJaccard: 0.88,
      sharedFingerprints: 11,
      leftFingerprintCount: 12,
      rightFingerprintCount: 12,
      flaggedForHumanReview: true,
      reviewLabel: 'flagged_for_human_review',
      explanation: 'Weighted Jaccard similarity is 0.9200. Flagged for human review. This is not a determination of plagiarism.',
      fragments: [
        {
          left: { startLine: 1, endLine: 3, excerpt: 'int a() { return 1; }' },
          right: { startLine: 1, endLine: 3, excerpt: 'int b() { return 1; }' },
          fingerprintHashes: ['0123456789abcdef'],
          note: 'Shared winnowed fingerprints.',
        },
      ],
    },
  ],
  clusters: [
    {
      clusterId: 1,
      submissionIds: [subs[0].id, subs[1].id],
      filenames: [subs[0].filename, subs[1].filename],
      size: 2,
      strongestSimilarity: 0.92,
      discoveredBy: 'bfs',
      confirmedByDfs: true,
      explanation: 'Connected group found with BFS and confirmed with DFS.',
    },
  ],
};
fs.writeFileSync(outputPath, JSON.stringify(report), 'utf8');
`,
      'utf8'
    );
  });

  after(async () => {
    await fs.rm(tmpDir, { recursive: true, force: true });
  });

  it('reports health and missing compiled C++ engine clearly', async () => {
    const ctx = await startTestServer();
    try {
      const res = await fetch(`${ctx.baseUrl}/api/health`);
      assert.equal(res.status, 200);
      const data = await res.json();
      assert.equal(data.ok, true);
      assert.equal(data.engine.available, false);
      assert.match(data.disclaimer, /human review/i);
    } finally {
      await ctx.close();
    }
  });

  it('creates assignments, loads samples, and returns 503 when C++ binary is absent', async () => {
    const ctx = await startTestServer();
    try {
      const createdRes = await fetch(`${ctx.baseUrl}/api/assignments`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ title: 'Lab 1: Loops', description: 'Intro C++ lab' }),
      });
      assert.equal(createdRes.status, 201);
      const { assignment } = await createdRes.json();

      const samplesRes = await fetch(
        `${ctx.baseUrl}/api/assignments/${assignment.id}/load-samples`,
        { method: 'POST' }
      );
      assert.equal(samplesRes.status, 201);
      const { submissions } = await samplesRes.json();
      assert.equal(submissions.length, 4);

      const runRes = await fetch(`${ctx.baseUrl}/api/assignments/${assignment.id}/runs`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ k: 5, window: 4, threshold: 0.6 }),
      });
      assert.equal(runRes.status, 503);
      const err = await runRes.json();
      assert.match(err.error, /not found/i);
    } finally {
      await ctx.close();
    }
  });

  it('rejects unsupported extensions and invalid review statuses', async () => {
    const ctx = await startTestServer();
    try {
      const { assignment } = await (
        await fetch(`${ctx.baseUrl}/api/assignments`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ title: 'Validation Test' }),
        })
      ).json();

      const badExt = await fetch(
        `${ctx.baseUrl}/api/assignments/${assignment.id}/submissions`,
        {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({
            submissions: [{ filename: 'notes.exe', source: 'MZ' }],
          }),
        }
      );
      assert.equal(badExt.status, 400);

      const form = new FormData();
      form.append(
        'files',
        new Blob(['int main() { return 0; }\n'], { type: 'text/plain' }),
        '../evil/solution.cpp'
      );
      const goodUpload = await fetch(
        `${ctx.baseUrl}/api/assignments/${assignment.id}/submissions`,
        { method: 'POST', body: form }
      );
      assert.equal(goodUpload.status, 201);
      const uploaded = await goodUpload.json();
      assert.equal(uploaded.submissions[0].filename, 'solution.cpp');
    } finally {
      await ctx.close();
    }
  });

  it('runs external process IPC via spawn, persists report, and tracks human reviews', async () => {
    const ctx = await startTestServer({
      engineRunner: ({ payload, timeoutMs }) =>
        runCppEngine({
          detectorPath: mockEngineScript,
          payload,
          timeoutMs,
          spawnArgsPrefix: [process.execPath],
        }),
    });
    try {
      const { assignment } = await (
        await fetch(`${ctx.baseUrl}/api/assignments`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ title: 'Lab 2: IPC' }),
        })
      ).json();

      await fetch(`${ctx.baseUrl}/api/assignments/${assignment.id}/submissions`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          submissions: [
            { filename: 'a.cpp', source: 'int a() { return 1; }\n' },
            { filename: 'b.cpp', source: 'int b() { return 1; }\n' },
          ],
        }),
      });

      const runRes = await fetch(`${ctx.baseUrl}/api/assignments/${assignment.id}/runs`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ k: 5, window: 4, threshold: 0.6, topK: 10 }),
      });
      assert.equal(runRes.status, 201);
      const { run } = await runRes.json();
      assert.equal(run.status, 'completed');
      assert.equal(run.summary.flaggedCount, 1);
      assert.equal(run.matches.length, 1);
      assert.equal(run.clusters.length, 1);
      assert.equal(run.matches[0].reviewLabel, 'flagged_for_human_review');
      assert.equal(run.matches[0].review.status, 'pending_review');

      const matchId = run.matches[0].id;
      const badStatus = await fetch(
        `${ctx.baseUrl}/api/runs/${run.id}/matches/${matchId}/review`,
        {
          method: 'PATCH',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ status: 'auto_plagiarized' }),
        }
      );
      assert.equal(badStatus.status, 400);

      const reviewRes = await fetch(
        `${ctx.baseUrl}/api/runs/${run.id}/matches/${matchId}/review`,
        {
          method: 'PATCH',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({
            status: 'needs_followup',
            reviewerName: 'Prof. Ada',
            notes: 'Schedule a brief walkthrough with both students.',
          }),
        }
      );
      assert.equal(reviewRes.status, 200);
      const { match: reviewed } = await reviewRes.json();
      assert.equal(reviewed.review.status, 'needs_followup');
      assert.equal(reviewed.review.reviewerName, 'Prof. Ada');
      assert.ok(reviewed.review.reviewedAt);

      const detailRes = await fetch(`${ctx.baseUrl}/api/runs/${run.id}/matches/${matchId}`);
      assert.equal(detailRes.status, 200);
      const detail = await detailRes.json();
      assert.equal(detail.leftSubmission.filename, 'a.cpp');
      assert.equal(detail.rightSubmission.filename, 'b.cpp');

      const exportRes = await fetch(`${ctx.baseUrl}/api/runs/${run.id}/export`);
      assert.equal(exportRes.status, 200);
      const exported = await exportRes.json();
      assert.equal(exported.run.matches[0].review.status, 'needs_followup');
      assert.match(exported.disclaimer, /does not by itself establish plagiarism/i);
    } finally {
      await ctx.close();
    }
  });
});
