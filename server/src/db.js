import { createHash, randomUUID } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { DISCLAIMER } from './config.js';

function nowIso() {
  return new Date().toISOString();
}

function sha256(text) {
  return createHash('sha256').update(text, 'utf8').digest('hex');
}

function parseJsonColumn(value, fallback) {
  if (!value) return fallback;
  try {
    return JSON.parse(value);
  } catch {
    return fallback;
  }
}

export function createDatabase(dbPath) {
  if (dbPath !== ':memory:') {
    fs.mkdirSync(path.dirname(dbPath), { recursive: true });
  }
  const db = new DatabaseSync(dbPath);
  db.exec('PRAGMA foreign_keys = ON;');
  if (dbPath !== ':memory:') {
    db.exec('PRAGMA journal_mode = WAL;');
  }

  db.exec(`
    CREATE TABLE IF NOT EXISTS assignments (
      id TEXT PRIMARY KEY,
      title TEXT NOT NULL,
      description TEXT NOT NULL DEFAULT '',
      created_at TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS submissions (
      id TEXT PRIMARY KEY,
      assignment_id TEXT NOT NULL,
      filename TEXT NOT NULL,
      student_name TEXT NOT NULL DEFAULT '',
      source TEXT NOT NULL,
      sha256 TEXT NOT NULL,
      size_bytes INTEGER NOT NULL,
      created_at TEXT NOT NULL,
      FOREIGN KEY (assignment_id) REFERENCES assignments(id) ON DELETE CASCADE
    );

    CREATE INDEX IF NOT EXISTS idx_submissions_assignment
      ON submissions(assignment_id);

    CREATE TABLE IF NOT EXISTS analysis_runs (
      id TEXT PRIMARY KEY,
      assignment_id TEXT NOT NULL,
      engine_version TEXT,
      k INTEGER NOT NULL,
      window_size INTEGER NOT NULL,
      threshold REAL NOT NULL,
      top_k INTEGER NOT NULL,
      status TEXT NOT NULL,
      summary_json TEXT,
      algorithms_json TEXT,
      disclaimer TEXT NOT NULL,
      scoring_note TEXT,
      error_message TEXT,
      created_at TEXT NOT NULL,
      completed_at TEXT,
      FOREIGN KEY (assignment_id) REFERENCES assignments(id) ON DELETE CASCADE
    );

    CREATE INDEX IF NOT EXISTS idx_runs_assignment
      ON analysis_runs(assignment_id, created_at DESC);

    CREATE TABLE IF NOT EXISTS run_documents (
      id TEXT PRIMARY KEY,
      run_id TEXT NOT NULL,
      submission_id TEXT NOT NULL,
      filename TEXT NOT NULL,
      token_count INTEGER NOT NULL,
      kgram_count INTEGER NOT NULL,
      fingerprint_count INTEGER NOT NULL,
      fingerprints_truncated INTEGER NOT NULL DEFAULT 0,
      note TEXT NOT NULL DEFAULT '',
      fingerprints_json TEXT NOT NULL,
      FOREIGN KEY (run_id) REFERENCES analysis_runs(id) ON DELETE CASCADE,
      FOREIGN KEY (submission_id) REFERENCES submissions(id) ON DELETE CASCADE
    );

    CREATE TABLE IF NOT EXISTS run_matches (
      id TEXT PRIMARY KEY,
      run_id TEXT NOT NULL,
      rank INTEGER NOT NULL,
      left_submission_id TEXT NOT NULL,
      right_submission_id TEXT NOT NULL,
      left_filename TEXT NOT NULL,
      right_filename TEXT NOT NULL,
      similarity REAL NOT NULL,
      unweighted_jaccard REAL NOT NULL,
      shared_fingerprints INTEGER NOT NULL,
      left_fingerprint_count INTEGER NOT NULL,
      right_fingerprint_count INTEGER NOT NULL,
      flagged_for_human_review INTEGER NOT NULL,
      review_label TEXT NOT NULL,
      explanation TEXT NOT NULL,
      fragments_json TEXT NOT NULL,
      review_status TEXT NOT NULL DEFAULT 'pending_review',
      reviewer_name TEXT NOT NULL DEFAULT '',
      review_notes TEXT NOT NULL DEFAULT '',
      reviewed_at TEXT,
      FOREIGN KEY (run_id) REFERENCES analysis_runs(id) ON DELETE CASCADE,
      FOREIGN KEY (left_submission_id) REFERENCES submissions(id) ON DELETE CASCADE,
      FOREIGN KEY (right_submission_id) REFERENCES submissions(id) ON DELETE CASCADE
    );

    CREATE INDEX IF NOT EXISTS idx_matches_run
      ON run_matches(run_id, rank ASC);

    CREATE TABLE IF NOT EXISTS run_clusters (
      id TEXT PRIMARY KEY,
      run_id TEXT NOT NULL,
      cluster_index INTEGER NOT NULL,
      size INTEGER NOT NULL,
      strongest_similarity REAL NOT NULL,
      discovered_by TEXT NOT NULL,
      confirmed_by_dfs INTEGER NOT NULL,
      submission_ids_json TEXT NOT NULL,
      filenames_json TEXT NOT NULL,
      explanation TEXT NOT NULL,
      FOREIGN KEY (run_id) REFERENCES analysis_runs(id) ON DELETE CASCADE
    );
  `);

  function mapAssignment(row) {
    if (!row) return null;
    return {
      id: row.id,
      title: row.title,
      description: row.description,
      createdAt: row.created_at,
      submissionCount: row.submission_count ?? 0,
      runCount: row.run_count ?? 0,
    };
  }

  function mapSubmission(row, includeSource = false) {
    if (!row) return null;
    const item = {
      id: row.id,
      assignmentId: row.assignment_id,
      filename: row.filename,
      studentName: row.student_name,
      sha256: row.sha256,
      sizeBytes: row.size_bytes,
      createdAt: row.created_at,
    };
    if (includeSource) {
      item.source = row.source;
    }
    return item;
  }

  function mapMatch(row) {
    if (!row) return null;
    return {
      id: row.id,
      runId: row.run_id,
      rank: row.rank,
      leftSubmissionId: row.left_submission_id,
      rightSubmissionId: row.right_submission_id,
      leftFilename: row.left_filename,
      rightFilename: row.right_filename,
      similarity: row.similarity,
      unweightedJaccard: row.unweighted_jaccard,
      sharedFingerprints: row.shared_fingerprints,
      leftFingerprintCount: row.left_fingerprint_count,
      rightFingerprintCount: row.right_fingerprint_count,
      flaggedForHumanReview: Boolean(row.flagged_for_human_review),
      reviewLabel: row.review_label,
      explanation: row.explanation,
      fragments: parseJsonColumn(row.fragments_json, []),
      review: {
        status: row.review_status,
        reviewerName: row.reviewer_name,
        notes: row.review_notes,
        reviewedAt: row.reviewed_at,
      },
    };
  }

  function mapCluster(row) {
    return {
      id: row.id,
      clusterId: row.cluster_index,
      size: row.size,
      strongestSimilarity: row.strongest_similarity,
      discoveredBy: row.discovered_by,
      confirmedByDfs: Boolean(row.confirmed_by_dfs),
      submissionIds: parseJsonColumn(row.submission_ids_json, []),
      filenames: parseJsonColumn(row.filenames_json, []),
      explanation: row.explanation,
    };
  }

  function mapRunSummary(row) {
    if (!row) return null;
    return {
      id: row.id,
      assignmentId: row.assignment_id,
      engineVersion: row.engine_version,
      parameters: {
        k: row.k,
        window: row.window_size,
        threshold: row.threshold,
        topK: row.top_k,
      },
      status: row.status,
      summary: parseJsonColumn(row.summary_json, null),
      algorithms: parseJsonColumn(row.algorithms_json, null),
      disclaimer: row.disclaimer,
      scoringNote: row.scoring_note,
      errorMessage: row.error_message,
      createdAt: row.created_at,
      completedAt: row.completed_at,
    };
  }

  return {
    raw: db,

    close() {
      db.close();
    },

    listAssignments() {
      const rows = db
        .prepare(`
          SELECT a.*,
            (SELECT COUNT(*) FROM submissions s WHERE s.assignment_id = a.id) AS submission_count,
            (SELECT COUNT(*) FROM analysis_runs r WHERE r.assignment_id = a.id) AS run_count
          FROM assignments a
          ORDER BY a.created_at DESC
        `)
        .all();
      return rows.map(mapAssignment);
    },

    getAssignment(id) {
      const row = db
        .prepare(`
          SELECT a.*,
            (SELECT COUNT(*) FROM submissions s WHERE s.assignment_id = a.id) AS submission_count,
            (SELECT COUNT(*) FROM analysis_runs r WHERE r.assignment_id = a.id) AS run_count
          FROM assignments a
          WHERE a.id = ?
        `)
        .get(id);
      return mapAssignment(row);
    },

    createAssignment({ title, description = '' }) {
      const id = randomUUID();
      const createdAt = nowIso();
      db.prepare(
        `INSERT INTO assignments (id, title, description, created_at) VALUES (?, ?, ?, ?)`
      ).run(id, title, description, createdAt);
      return this.getAssignment(id);
    },

    deleteAssignment(id) {
      const result = db.prepare(`DELETE FROM assignments WHERE id = ?`).run(id);
      return result.changes > 0;
    },

    listSubmissions(assignmentId, { includeSource = false } = {}) {
      const columns = includeSource
        ? '*'
        : 'id, assignment_id, filename, student_name, sha256, size_bytes, created_at';
      const rows = db
        .prepare(
          `SELECT ${columns} FROM submissions WHERE assignment_id = ? ORDER BY created_at ASC, filename ASC`
        )
        .all(assignmentId);
      return rows.map((row) => mapSubmission(row, includeSource));
    },

    getSubmission(id, { includeSource = true } = {}) {
      const row = db.prepare(`SELECT * FROM submissions WHERE id = ?`).get(id);
      return mapSubmission(row, includeSource);
    },

    addSubmissions(assignmentId, items) {
      const stmt = db.prepare(`
        INSERT INTO submissions (id, assignment_id, filename, student_name, source, sha256, size_bytes, created_at)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?)
      `);
      const created = [];
      db.exec('BEGIN');
      try {
        for (const item of items) {
          const id = randomUUID();
          const createdAt = nowIso();
          const sizeBytes = Buffer.byteLength(item.source, 'utf8');
          const hash = sha256(item.source);
          stmt.run(
            id,
            assignmentId,
            item.filename,
            item.studentName ?? '',
            item.source,
            hash,
            sizeBytes,
            createdAt
          );
          created.push({
            id,
            assignmentId,
            filename: item.filename,
            studentName: item.studentName ?? '',
            sha256: hash,
            sizeBytes,
            createdAt,
          });
        }
        db.exec('COMMIT');
      } catch (err) {
        db.exec('ROLLBACK');
        throw err;
      }
      return created;
    },

    deleteSubmission(id) {
      const result = db.prepare(`DELETE FROM submissions WHERE id = ?`).run(id);
      return result.changes > 0;
    },

    createRunRecord(assignmentId, params) {
      const id = randomUUID();
      const createdAt = nowIso();
      db.prepare(`
        INSERT INTO analysis_runs
          (id, assignment_id, k, window_size, threshold, top_k, status, disclaimer, created_at)
        VALUES (?, ?, ?, ?, ?, ?, 'running', ?, ?)
      `).run(
        id,
        assignmentId,
        params.k,
        params.window,
        params.threshold,
        params.topK,
        DISCLAIMER,
        createdAt
      );
      return id;
    },

    failRunRecord(runId, message) {
      db.prepare(`
        UPDATE analysis_runs
        SET status = 'failed', error_message = ?, completed_at = ?
        WHERE id = ?
      `).run(String(message).slice(0, 1000), nowIso(), runId);
    },

    saveRunReport(runId, report) {
      const completedAt = nowIso();
      db.exec('BEGIN');
      try {
        db.prepare(`
          UPDATE analysis_runs
          SET status = 'completed',
              engine_version = ?,
              summary_json = ?,
              algorithms_json = ?,
              disclaimer = ?,
              scoring_note = ?,
              error_message = NULL,
              completed_at = ?
          WHERE id = ?
        `).run(
          report.engineVersion ?? null,
          JSON.stringify(report.summary ?? {}),
          JSON.stringify(report.algorithms ?? {}),
          report.disclaimer ?? DISCLAIMER,
          report.scoringNote ?? null,
          completedAt,
          runId
        );

        const insertDoc = db.prepare(`
          INSERT INTO run_documents
            (id, run_id, submission_id, filename, token_count, kgram_count, fingerprint_count, fingerprints_truncated, note, fingerprints_json)
          VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        `);
        for (const doc of report.documents ?? []) {
          insertDoc.run(
            randomUUID(),
            runId,
            doc.submissionId,
            doc.filename,
            doc.tokenCount ?? 0,
            doc.kgramCount ?? 0,
            doc.fingerprintCount ?? 0,
            doc.fingerprintsTruncated ? 1 : 0,
            doc.note ?? '',
            JSON.stringify(doc.fingerprints ?? [])
          );
        }

        const insertMatch = db.prepare(`
          INSERT INTO run_matches
            (id, run_id, rank, left_submission_id, right_submission_id, left_filename, right_filename,
             similarity, unweighted_jaccard, shared_fingerprints, left_fingerprint_count,
             right_fingerprint_count, flagged_for_human_review, review_label, explanation, fragments_json)
          VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        `);
        for (const match of report.matches ?? []) {
          insertMatch.run(
            randomUUID(),
            runId,
            match.rank,
            match.leftSubmissionId,
            match.rightSubmissionId,
            match.leftFilename,
            match.rightFilename,
            match.similarity,
            match.unweightedJaccard,
            match.sharedFingerprints,
            match.leftFingerprintCount,
            match.rightFingerprintCount,
            match.flaggedForHumanReview ? 1 : 0,
            match.reviewLabel,
            match.explanation,
            JSON.stringify(match.fragments ?? [])
          );
        }

        const insertCluster = db.prepare(`
          INSERT INTO run_clusters
            (id, run_id, cluster_index, size, strongest_similarity, discovered_by, confirmed_by_dfs,
             submission_ids_json, filenames_json, explanation)
          VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        `);
        for (const cluster of report.clusters ?? []) {
          insertCluster.run(
            randomUUID(),
            runId,
            cluster.clusterId,
            cluster.size,
            cluster.strongestSimilarity,
            cluster.discoveredBy,
            cluster.confirmedByDfs ? 1 : 0,
            JSON.stringify(cluster.submissionIds ?? []),
            JSON.stringify(cluster.filenames ?? []),
            cluster.explanation
          );
        }

        db.exec('COMMIT');
      } catch (err) {
        db.exec('ROLLBACK');
        throw err;
      }
      return this.getRunDetails(runId);
    },

    listRuns(assignmentId) {
      const rows = db
        .prepare(
          `SELECT * FROM analysis_runs WHERE assignment_id = ? ORDER BY created_at DESC`
        )
        .all(assignmentId);
      return rows.map(mapRunSummary);
    },

    getRunDetails(runId, { includeFingerprints = false } = {}) {
      const runRow = db.prepare(`SELECT * FROM analysis_runs WHERE id = ?`).get(runId);
      if (!runRow) return null;

      const docRows = db
        .prepare(`SELECT * FROM run_documents WHERE run_id = ? ORDER BY filename ASC`)
        .all(runId);
      const matchRows = db
        .prepare(`SELECT * FROM run_matches WHERE run_id = ? ORDER BY rank ASC`)
        .all(runId);
      const clusterRows = db
        .prepare(`SELECT * FROM run_clusters WHERE run_id = ? ORDER BY cluster_index ASC`)
        .all(runId);

      return {
        ...mapRunSummary(runRow),
        documents: docRows.map((row) => {
          const item = {
            submissionId: row.submission_id,
            filename: row.filename,
            tokenCount: row.token_count,
            kgramCount: row.kgram_count,
            fingerprintCount: row.fingerprint_count,
            fingerprintsTruncated: Boolean(row.fingerprints_truncated),
            note: row.note,
          };
          if (includeFingerprints) {
            item.fingerprints = parseJsonColumn(row.fingerprints_json, []);
          }
          return item;
        }),
        matches: matchRows.map(mapMatch),
        clusters: clusterRows.map(mapCluster),
      };
    },

    getMatch(runId, matchId) {
      const row = db
        .prepare(`SELECT * FROM run_matches WHERE run_id = ? AND id = ?`)
        .get(runId, matchId);
      return mapMatch(row);
    },

    updateMatchReview(runId, matchId, { status, reviewerName, notes }) {
      const reviewedAt = nowIso();
      const result = db
        .prepare(`
          UPDATE run_matches
          SET review_status = ?, reviewer_name = ?, review_notes = ?, reviewed_at = ?
          WHERE run_id = ? AND id = ?
        `)
        .run(status, reviewerName, notes, reviewedAt, runId, matchId);
      if (result.changes === 0) return null;
      return this.getMatch(runId, matchId);
    },
  };
}
