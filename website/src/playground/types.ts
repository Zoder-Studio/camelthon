export type RuntimeState = 'unavailable' | 'ready' | 'running';

export interface ProjectFile {
  path: string;
  content: string;
}

export interface Project {
  name: string;
  entry: string;
  files: ProjectFile[];
}

export interface Diagnostic {
  kind: 'error' | 'warning' | 'info';
  message: string;
  file?: string;
  line?: number;
}

export interface RunRequest {
  project: Project;
  entry: string;
  stdin: string;
  args: string[];
}

export interface RunResult {
  ok: boolean;
  stdout: string;
  stderr: string;
  diagnostics: Diagnostic[];
  exitCode: number | null;
  durationMs: number;
}

export interface PlaygroundRuntime {
  readonly name: string;
  readonly state: RuntimeState;
  readonly detail: string;
  run(req: RunRequest): Promise<RunResult>;
  stop(): void;
}

export interface PlaygroundSettings {
  fontSize: number;
  wordWrap: boolean;
  tabSize: number;
}
