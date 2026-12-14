import type { PlaygroundRuntime, RunRequest, RunResult } from './types';

export class UnavailableRuntime implements PlaygroundRuntime {
  readonly name = 'Camelthon runtime (browser)';
  readonly state = 'unavailable' as const;
  readonly detail =
    'Real browser execution is not available in this build. The Camelthon interpreter depends on POSIX APIs and no WASM build is bundled. ' +
    'Run projects locally with `cln run <entry>` or `cln build <entry>`.';

  async run(_req: RunRequest): Promise<RunResult> {
    const msg =
      'Execution engine not available in this build.\n\n' +
      'This playground does not fake Camelthon output. To run this project locally:\n' +
      '  cln run ' + (_req.entry || 'main.cmltn') + '\n\n' +
      'Why: the reference interpreter uses POSIX APIs (process/stdio/sockets) and there is no WASI/emscripten runtime bundle in this website build yet. ' +
      'See /advanced/wasm/ for the integration plan.';
    return {
      ok: false,
      stdout: '',
      stderr: msg,
      diagnostics: [
        {
          kind: 'info',
          message: 'Browser execution engine not available. Use the local `cln` CLI to run this project.',
        },
      ],
      exitCode: null,
      durationMs: 0,
    };
  }

  stop(): void {
    /* no-op */
  }
}

export function createRuntime(): PlaygroundRuntime {
  // Future: detect a WASM runtime bundle here and return a WasmRuntime.
  return new UnavailableRuntime();
}
