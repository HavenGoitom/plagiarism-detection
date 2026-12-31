import { spawn } from 'node:child_process';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';

export class EngineUnavailableError extends Error {
  constructor(message, detectorPath) {
    super(message);
    this.name = 'EngineUnavailableError';
    this.status = 503;
    this.detectorPath = detectorPath;
  }
}

export class EngineExecutionError extends Error {
  constructor(message, details = {}) {
    super(message);
    this.name = 'EngineExecutionError';
    this.status = 502;
    this.details = details;
  }
}

const MAX_STDERR_BYTES = 16_384;

export async function checkEngineBinary(detectorPath) {
  try {
    const stat = await fs.stat(detectorPath);
    if (!stat.isFile()) {
      return {
        available: false,
        detectorPath,
        reason: 'Configured DETECTOR_PATH is not a regular file.',
      };
    }
    return { available: true, detectorPath, reason: null };
  } catch {
    const buildHint =
      process.platform === 'win32'
        ? 'Run detection-engine/build.ps1 with GCC 16 (or build in WSL/Linux with make).'
        : 'Run `make` in detection-engine/ with GCC 16 (or clang++).';
    return {
      available: false,
      detectorPath,
      reason: `Compiled C++ detector binary not found at "${detectorPath}". ${buildHint}`,
    };
  }
}

/**
 * Invokes the standalone C++ detection engine as a separate child process.
 * Passes analysis input and receives explainable JSON output via temp files.
 */
export async function runCppEngine({
  detectorPath,
  payload,
  timeoutMs = 30_000,
  spawnArgsPrefix = [],
}) {
  const status = await checkEngineBinary(detectorPath);
  if (!status.available) {
    throw new EngineUnavailableError(status.reason, detectorPath);
  }

  const tempDir = await fs.mkdtemp(path.join(os.tmpdir(), 'scpde-run-'));
  const inputPath = path.join(tempDir, 'request.json');
  const outputPath = path.join(tempDir, 'report.json');

  try {
    await fs.writeFile(inputPath, JSON.stringify(payload), 'utf8');

    const command = spawnArgsPrefix.length > 0 ? spawnArgsPrefix[0] : detectorPath;
    const args = [
      ...spawnArgsPrefix.slice(1),
      ...(spawnArgsPrefix.length > 0 ? [detectorPath] : []),
      '--input',
      inputPath,
      '--output',
      outputPath,
    ];

    const exitResult = await new Promise((resolve, reject) => {
      const child = spawn(command, args, {
        shell: false,
        windowsHide: true,
        stdio: ['ignore', 'pipe', 'pipe'],
      });

      let stderr = '';
      let timedOut = false;

      const timer = setTimeout(() => {
        timedOut = true;
        child.kill('SIGKILL');
      }, timeoutMs);

      child.stderr.on('data', (chunk) => {
        if (stderr.length < MAX_STDERR_BYTES) {
          stderr += chunk.toString('utf8').slice(0, MAX_STDERR_BYTES - stderr.length);
        }
      });

      // Drain stdout so the child never blocks if it prints unexpected output.
      child.stdout.resume();

      child.on('error', (error) => {
        clearTimeout(timer);
        reject(
          new EngineExecutionError(
            `Failed to launch C++ detector process: ${error.message}`,
            { detectorPath, code: error.code }
          )
        );
      });

      child.on('close', (code, signal) => {
        clearTimeout(timer);
        resolve({ code, signal, stderr: stderr.trim(), timedOut });
      });
    });

    if (exitResult.timedOut) {
      throw new EngineExecutionError(
        `C++ detector timed out after ${timeoutMs} ms.`,
        { timeoutMs }
      );
    }

    let rawReport;
    try {
      rawReport = await fs.readFile(outputPath, 'utf8');
    } catch {
      throw new EngineExecutionError(
        `C++ detector exited with code ${exitResult.code} without producing an output report.`,
        {
          exitCode: exitResult.code,
          signal: exitResult.signal,
          stderr: exitResult.stderr,
        }
      );
    }

    let report;
    try {
      report = JSON.parse(rawReport);
    } catch (error) {
      throw new EngineExecutionError(
        `C++ detector produced invalid JSON: ${error.message}`,
        { exitCode: exitResult.code, stderr: exitResult.stderr }
      );
    }

    if (exitResult.code !== 0 || report?.ok !== true) {
      const engineMsg =
        typeof report?.error === 'string'
          ? report.error
          : exitResult.stderr || `exit code ${exitResult.code}`;
      throw new EngineExecutionError(`C++ detector reported an error: ${engineMsg}`, {
        exitCode: exitResult.code,
        stderr: exitResult.stderr,
      });
    }

    if (!report.summary || !Array.isArray(report.matches) || !Array.isArray(report.clusters)) {
      throw new EngineExecutionError(
        'C++ detector output is missing required report sections (summary, matches, clusters).'
      );
    }

    return report;
  } finally {
    await fs.rm(tempDir, { recursive: true, force: true }).catch(() => {});
  }
}
