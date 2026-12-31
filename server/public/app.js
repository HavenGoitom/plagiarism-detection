const state = {
  assignments: [],
  activeAssignmentId: null,
  submissions: [],
  runs: [],
  activeRun: null,
  activeMatch: null,
  engine: null,
};

const REVIEW_LABELS = {
  pending_review: { label: 'Pending Review', cls: 'status-warn' },
  needs_followup: { label: 'Needs Follow-up', cls: 'status-info' },
  cleared: { label: 'Cleared', cls: 'status-ok' },
  escalated: { label: 'Escalated', cls: 'status-warn' },
};

const $ = (id) => document.getElementById(id);

let toastTimer = null;
function toast(message) {
  const el = $('toast');
  el.textContent = message;
  el.classList.remove('hidden');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.add('hidden'), 3500);
}

async function api(url, options = {}) {
  const res = await fetch(url, options);
  const data = await res.json().catch(() => ({}));
  if (!res.ok) {
    const err = new Error(data.error || `Request failed (${res.status})`);
    err.status = res.status;
    throw err;
  }
  return data;
}

function formatBytes(bytes) {
  if (bytes < 1024) return `${bytes} B`;
  return `${(bytes / 1024).toFixed(1)} KB`;
}

function formatScore(value) {
  return Number(value ?? 0).toFixed(3);
}

function renderEngineStatus() {
  const pill = $('engine-status');
  const warning = $('engine-warning');
  if (!state.engine) return;
  if (state.engine.available) {
    pill.textContent = 'C++17 Engine Ready';
    pill.className = 'status-pill status-ok';
    warning.classList.add('hidden');
  } else {
    pill.textContent = 'C++17 Engine Not Built';
    pill.className = 'status-pill status-warn';
    warning.textContent = state.engine.reason;
    warning.classList.remove('hidden');
  }
}

function renderAssignments() {
  const list = $('assignment-list');
  list.replaceChildren();
  $('assignment-empty').classList.toggle('hidden', state.assignments.length > 0);

  for (const item of state.assignments) {
    const li = document.createElement('li');
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className =
      'assignment-item' + (item.id === state.activeAssignmentId ? ' active' : '');
    btn.addEventListener('click', () => selectAssignment(item.id));

    const title = document.createElement('strong');
    title.textContent = item.title;
    const meta = document.createElement('span');
    meta.textContent = `${item.submissionCount} submission(s) · ${item.runCount} run(s)`;
    btn.append(title, meta);
    li.append(btn);
    list.append(li);
  }
}

function renderSubmissions() {
  const tbody = $('submission-list');
  tbody.replaceChildren();
  $('submission-count').textContent = String(state.submissions.length);
  $('submission-empty').classList.toggle('hidden', state.submissions.length > 0);
  $('submissions-wrap').classList.toggle('hidden', state.submissions.length === 0);

  for (const sub of state.submissions) {
    const tr = document.createElement('tr');
    const tdName = document.createElement('td');
    tdName.className = 'mono';
    tdName.textContent = sub.filename;

    const tdStudent = document.createElement('td');
    tdStudent.textContent = sub.studentName || '—';

    const tdSize = document.createElement('td');
    tdSize.textContent = formatBytes(sub.sizeBytes);

    const tdHash = document.createElement('td');
    tdHash.className = 'mono muted';
    tdHash.textContent = sub.sha256.slice(0, 12);

    const tdAct = document.createElement('td');
    tdAct.className = 'col-actions';
    const delBtn = document.createElement('button');
    delBtn.type = 'button';
    delBtn.className = 'btn btn-sm btn-ghost-danger';
    delBtn.textContent = 'Remove';
    delBtn.addEventListener('click', () => deleteSubmission(sub.id));
    tdAct.append(delBtn);

    tr.append(tdName, tdStudent, tdSize, tdHash, tdAct);
    tbody.append(tr);
  }
}

function renderRunSelector() {
  const card = $('runs-card');
  if (state.runs.length === 0) {
    card.classList.add('hidden');
    return;
  }
  card.classList.remove('hidden');
  const select = $('run-select');
  select.replaceChildren();
  for (const run of state.runs) {
    const opt = document.createElement('option');
    opt.value = run.id;
    const stamp = new Date(run.createdAt).toLocaleString();
    opt.textContent = `${stamp} · k=${run.parameters.k} w=${run.parameters.window} t=${run.parameters.threshold} (${run.status})`;
    if (state.activeRun?.id === run.id) opt.selected = true;
    select.append(opt);
  }
}

function renderActiveRun() {
  const run = state.activeRun;
  if (!run) return;
  $('btn-export-run').href = `/api/runs/${run.id}/export`;
  $('run-meta').textContent = `Engine v${run.engineVersion || 'n/a'} · k=${run.parameters.k}, window=${run.parameters.window}, threshold=${run.parameters.threshold}`;

  const errBox = $('run-error');
  const content = $('run-content');
  if (run.status === 'failed') {
    errBox.textContent = run.errorMessage || 'Run failed.';
    errBox.classList.remove('hidden');
    content.classList.add('hidden');
    return;
  }
  errBox.classList.add('hidden');
  content.classList.remove('hidden');

  const summary = run.summary || {};
  $('metric-comparisons').textContent = String(summary.comparisons ?? 0);
  $('metric-flagged').textContent = String(summary.flaggedCount ?? 0);
  $('metric-clusters').textContent = String(summary.clusterCount ?? 0);
  $('metric-max').textContent = formatScore(summary.maxSimilarity ?? 0);

  const strip = $('algo-strip');
  strip.replaceChildren();
  if (run.algorithms) {
    for (const [stage, impl] of Object.entries(run.algorithms)) {
      const chip = document.createElement('span');
      chip.className = 'chip';
      chip.textContent = `${stage}: ${impl}`;
      strip.append(chip);
    }
  }

  const clustersWrap = $('clusters-list');
  clustersWrap.replaceChildren();
  const clusters = run.clusters || [];
  $('clusters-empty').classList.toggle('hidden', clusters.length > 0);
  for (const cluster of clusters) {
    const card = document.createElement('div');
    card.className = 'cluster-card';
    const title = document.createElement('strong');
    title.textContent = `Cluster #${cluster.clusterId} · ${cluster.size} submissions (max ${formatScore(cluster.strongestSimilarity)})`;
    const files = document.createElement('div');
    files.className = 'mono';
    files.textContent = cluster.filenames.join(', ');
    const meta = document.createElement('div');
    meta.className = 'muted small';
    meta.textContent = `Found by ${cluster.discoveredBy.toUpperCase()} · Confirmed by DFS: ${cluster.confirmedByDfs ? 'Yes' : 'No'}`;
    card.append(title, files, meta);
    clustersWrap.append(card);
  }

  const tbody = $('matches-list');
  tbody.replaceChildren();
  const matches = run.matches || [];
  $('matches-empty').classList.toggle('hidden', matches.length > 0);
  for (const match of matches) {
    const tr = document.createElement('tr');
    const tdRank = document.createElement('td');
    tdRank.textContent = String(match.rank);

    const tdPair = document.createElement('td');
    tdPair.className = 'mono';
    tdPair.textContent = `${match.leftFilename} ↔ ${match.rightFilename}`;

    const tdWeighted = document.createElement('td');
    const strong = document.createElement('strong');
    strong.textContent = formatScore(match.similarity);
    tdWeighted.append(strong);

    const tdUnweighted = document.createElement('td');
    tdUnweighted.textContent = formatScore(match.unweightedJaccard);

    const tdShared = document.createElement('td');
    tdShared.textContent = `${match.sharedFingerprints} / (${match.leftFingerprintCount}, ${match.rightFingerprintCount})`;

    const tdFlag = document.createElement('td');
    const flagPill = document.createElement('span');
    if (match.flaggedForHumanReview) {
      flagPill.className = 'status-pill status-warn';
      flagPill.textContent = 'Flagged for Review';
    } else {
      flagPill.className = 'status-pill status-neutral';
      flagPill.textContent = 'Below Threshold';
    }
    tdFlag.append(flagPill);

    const tdReview = document.createElement('td');
    const revMeta = REVIEW_LABELS[match.review?.status] || REVIEW_LABELS.pending_review;
    const revPill = document.createElement('span');
    revPill.className = `status-pill ${revMeta.cls}`;
    revPill.textContent = revMeta.label;
    tdReview.append(revPill);

    const tdAct = document.createElement('td');
    tdAct.className = 'col-actions';
    const inspectBtn = document.createElement('button');
    inspectBtn.type = 'button';
    inspectBtn.className = 'btn btn-sm btn-secondary';
    inspectBtn.textContent = 'Inspect';
    inspectBtn.addEventListener('click', () => openEvidence(run.id, match.id));
    tdAct.append(inspectBtn);

    tr.append(tdRank, tdPair, tdWeighted, tdUnweighted, tdShared, tdFlag, tdReview, tdAct);
    tbody.append(tr);
  }
}

function renderCodePane(container, source, highlightedLines) {
  container.replaceChildren();
  const lines = String(source ?? '').split(/\r?\n/);
  lines.forEach((lineText, idx) => {
    const lineNum = idx + 1;
    const row = document.createElement('div');
    row.className = 'code-line' + (highlightedLines.has(lineNum) ? ' matched' : '');
    const numSpan = document.createElement('span');
    numSpan.className = 'line-num';
    numSpan.textContent = String(lineNum);
    const codeSpan = document.createElement('span');
    codeSpan.textContent = lineText || ' ';
    row.append(numSpan, codeSpan);
    container.append(row);
  });
}

async function openEvidence(runId, matchId) {
  try {
    const data = await api(`/api/runs/${runId}/matches/${matchId}`);
    const { match, leftSubmission, rightSubmission } = data;
    state.activeMatch = match;

    $('evidence-title').textContent = `${match.leftFilename} ↔ ${match.rightFilename}`;
    $('evidence-subtitle').textContent =
      `Weighted Jaccard ${formatScore(match.similarity)} · Unweighted ${formatScore(match.unweightedJaccard)} · ${match.sharedFingerprints} shared fingerprints`;
    $('evidence-explanation').textContent = match.explanation;

    const leftLines = new Set();
    const rightLines = new Set();
    const fragWrap = $('evidence-fragments');
    fragWrap.replaceChildren();
    const fragments = match.fragments || [];
    if (fragments.length === 0) {
      const p = document.createElement('p');
      p.className = 'muted small';
      p.textContent = 'No merged line fragments returned.';
      fragWrap.append(p);
    } else {
      for (const frag of fragments) {
        for (let l = frag.left.startLine; l <= frag.left.endLine; l++) leftLines.add(l);
        for (let r = frag.right.startLine; r <= frag.right.endLine; r++) rightLines.add(r);

        const card = document.createElement('div');
        card.className = 'fragment-card';
        const meta = document.createElement('div');
        meta.className = 'fragment-meta';
        meta.textContent =
          `${match.leftFilename} lines ${frag.left.startLine}–${frag.left.endLine}  ↔  ${match.rightFilename} lines ${frag.right.startLine}–${frag.right.endLine}  |  hashes: ${(frag.fingerprintHashes || []).slice(0, 4).join(', ')}`;

        const compare = document.createElement('div');
        compare.className = 'code-compare';
        const lp = document.createElement('pre');
        lp.className = 'code-pane code-block';
        lp.style.padding = '0.5rem 0.65rem';
        lp.textContent = frag.left.excerpt;
        const rp = document.createElement('pre');
        rp.className = 'code-pane code-block';
        rp.style.padding = '0.5rem 0.65rem';
        rp.textContent = frag.right.excerpt;
        compare.append(lp, rp);

        card.append(meta, compare);
        fragWrap.append(card);
      }
    }

    $('code-left-header').textContent = leftSubmission.filename;
    $('code-right-header').textContent = rightSubmission.filename;
    renderCodePane($('code-left'), leftSubmission.source, leftLines);
    renderCodePane($('code-right'), rightSubmission.source, rightLines);

    $('review-status').value = match.review?.status || 'pending_review';
    $('review-name').value = match.review?.reviewerName || '';
    $('review-notes').value = match.review?.notes || '';
    $('review-saved-at').textContent = match.review?.reviewedAt
      ? `Last reviewed ${new Date(match.review.reviewedAt).toLocaleString()}`
      : 'Not reviewed yet';

    $('dialog-evidence').showModal();
  } catch (err) {
    toast(err.message);
  }
}

async function refreshHealth() {
  try {
    const data = await api('/api/health');
    state.engine = data.engine;
    renderEngineStatus();
  } catch {
    $('engine-status').textContent = 'Server unreachable';
  }
}

async function refreshAssignments() {
  const data = await api('/api/assignments');
  state.assignments = data.assignments;
  renderAssignments();
  if (!state.activeAssignmentId && state.assignments.length > 0) {
    await selectAssignment(state.assignments[0].id);
  } else if (state.assignments.length === 0) {
    state.activeAssignmentId = null;
    $('welcome-state').classList.remove('hidden');
    $('assignment-view').classList.add('hidden');
  }
}

async function selectAssignment(id) {
  state.activeAssignmentId = id;
  const data = await api(`/api/assignments/${id}`);
  state.submissions = data.submissions;
  state.runs = data.runs;
  state.activeRun = null;

  $('welcome-state').classList.add('hidden');
  $('assignment-view').classList.remove('hidden');
  $('active-title').textContent = data.assignment.title;
  $('active-desc').textContent = data.assignment.description || 'No description provided.';

  renderAssignments();
  renderSubmissions();
  renderRunSelector();

  if (state.runs.length > 0) {
    await loadRun(state.runs[0].id);
  }
}

async function loadRun(runId) {
  const data = await api(`/api/runs/${runId}`);
  state.activeRun = data.run;
  renderRunSelector();
  renderActiveRun();
}

async function deleteSubmission(submissionId) {
  try {
    await api(`/api/submissions/${submissionId}`, { method: 'DELETE' });
    toast('Submission removed.');
    await selectAssignment(state.activeAssignmentId);
    await refreshAssignments();
  } catch (err) {
    toast(err.message);
  }
}

function wireEvents() {
  $('btn-new-assignment').addEventListener('click', () => $('dialog-assignment').showModal());
  $('btn-welcome-create').addEventListener('click', () => $('dialog-assignment').showModal());

  for (const btn of document.querySelectorAll('[data-close]')) {
    btn.addEventListener('click', () => $(btn.dataset.close).close());
  }

  $('form-assignment').addEventListener('submit', async (event) => {
    event.preventDefault();
    const title = $('assignment-title').value.trim();
    const description = $('assignment-desc').value.trim();
    try {
      const { assignment } = await api('/api/assignments', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ title, description }),
      });
      $('form-assignment').reset();
      $('dialog-assignment').close();
      state.activeAssignmentId = assignment.id;
      await refreshAssignments();
      await selectAssignment(assignment.id);
      toast('Assignment created.');
    } catch (err) {
      toast(err.message);
    }
  });

  $('btn-delete-assignment').addEventListener('click', async () => {
    if (!state.activeAssignmentId) return;
    if (!confirm('Delete this assignment and all its submissions and runs?')) return;
    try {
      await api(`/api/assignments/${state.activeAssignmentId}`, { method: 'DELETE' });
      state.activeAssignmentId = null;
      await refreshAssignments();
      toast('Assignment deleted.');
    } catch (err) {
      toast(err.message);
    }
  });

  $('btn-load-samples').addEventListener('click', async () => {
    if (!state.activeAssignmentId) return;
    try {
      const { submissions } = await api(
        `/api/assignments/${state.activeAssignmentId}/load-samples`,
        { method: 'POST' }
      );
      await refreshAssignments();
      await selectAssignment(state.activeAssignmentId);
      toast(`Loaded ${submissions.length} sample C++ files.`);
    } catch (err) {
      toast(err.message);
    }
  });

  $('file-input').addEventListener('change', async (event) => {
    const files = event.target.files;
    if (!files || files.length === 0 || !state.activeAssignmentId) return;
    const form = new FormData();
    for (const file of files) form.append('files', file);
    try {
      const { submissions } = await api(
        `/api/assignments/${state.activeAssignmentId}/submissions`,
        { method: 'POST', body: form }
      );
      event.target.value = '';
      await refreshAssignments();
      await selectAssignment(state.activeAssignmentId);
      toast(`Uploaded ${submissions.length} file(s).`);
    } catch (err) {
      event.target.value = '';
      toast(err.message);
    }
  });

  $('run-form').addEventListener('submit', async (event) => {
    event.preventDefault();
    if (!state.activeAssignmentId) return;
    const btn = $('btn-run-analysis');
    btn.disabled = true;
    btn.textContent = 'Running C++ Engine…';
    try {
      const payload = {
        k: Number($('param-k').value),
        window: Number($('param-window').value),
        threshold: Number($('param-threshold').value),
        topK: Number($('param-topk').value),
      };
      const { run } = await api(`/api/assignments/${state.activeAssignmentId}/runs`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload),
      });
      await refreshAssignments();
      const data = await api(`/api/assignments/${state.activeAssignmentId}`);
      state.runs = data.runs;
      state.activeRun = run;
      renderRunSelector();
      renderActiveRun();
      toast('Analysis complete.');
    } catch (err) {
      toast(err.message);
      if (state.activeAssignmentId) {
        const data = await api(`/api/assignments/${state.activeAssignmentId}`);
        state.runs = data.runs;
        renderRunSelector();
        if (state.runs.length > 0) await loadRun(state.runs[0].id);
      }
    } finally {
      btn.disabled = false;
      btn.textContent = 'Run Similarity Check';
    }
  });

  $('run-select').addEventListener('change', (event) => {
    loadRun(event.target.value);
  });

  $('form-review').addEventListener('submit', async (event) => {
    event.preventDefault();
    if (!state.activeRun || !state.activeMatch) return;
    try {
      const { match } = await api(
        `/api/runs/${state.activeRun.id}/matches/${state.activeMatch.id}/review`,
        {
          method: 'PATCH',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({
            status: $('review-status').value,
            reviewerName: $('review-name').value.trim(),
            notes: $('review-notes').value.trim(),
          }),
        }
      );
      state.activeMatch = match;
      $('review-saved-at').textContent = `Saved ${new Date(match.review.reviewedAt).toLocaleString()}`;
      await loadRun(state.activeRun.id);
      toast('Human review decision saved.');
    } catch (err) {
      toast(err.message);
    }
  });
}

wireEvents();
await refreshHealth();
await refreshAssignments();
