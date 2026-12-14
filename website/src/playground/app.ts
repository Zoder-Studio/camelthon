import { basicSetup } from 'codemirror';
import { Compartment, EditorState } from '@codemirror/state';
import { EditorView, keymap } from '@codemirror/view';
import { camelthonLanguage } from './camelthon-language';
import { createRuntime } from './runtime';
import {
  buildShareUrl,
  cloneProject,
  decodeProject,
  encodeProject,
  downloadProject,
  formatSource,
  nextFileName,
  projectFromHash,
  sanitizePath,
} from './project';
import { defaultProject, examples } from './examples';
import type { Diagnostic, PlaygroundSettings, Project } from './types';

const STORAGE_PROJECT = 'camelthon.playground.project';
const STORAGE_SETTINGS = 'camelthon.playground.settings';
const STORAGE_SPLIT = 'camelthon.playground.split';

function must<T extends Element>(selector: string, root: ParentNode = document): T {
  const el = root.querySelector<T>(selector);
  if (!el) throw new Error(`Missing element: ${selector}`);
  return el;
}

function loadSettings(): PlaygroundSettings {
  try {
    const raw = localStorage.getItem(STORAGE_SETTINGS);
    if (raw) {
      const parsed = JSON.parse(raw) as Partial<PlaygroundSettings>;
      return {
        fontSize: clampNumber(parsed.fontSize, 12, 22, 14),
        wordWrap: parsed.wordWrap !== false,
        tabSize: [2, 4, 8].includes(Number(parsed.tabSize)) ? Number(parsed.tabSize) : 4,
      };
    }
  } catch {}
  return { fontSize: 14, wordWrap: true, tabSize: 4 };
}

function clampNumber(value: unknown, min: number, max: number, fallback: number): number {
  const n = Number(value);
  if (!Number.isFinite(n)) return fallback;
  return Math.min(max, Math.max(min, Math.round(n)));
}

function loadInitialProject(): Project {
  const fromHash = projectFromHash(window.location.hash);
  if (fromHash) return fromHash;
  try {
    const raw = localStorage.getItem(STORAGE_PROJECT);
    if (raw) {
      const decoded = decodeProject(raw);
      if (decoded) return decoded;
    }
  } catch {}
  return cloneProject(defaultProject);
}

const runtime = createRuntime();
let project = loadInitialProject();
let activePath = project.entry;
let settings = loadSettings();
let saveTimer: number | undefined;

const els = {
  app: must<HTMLElement>('[data-app]'),
  projectName: must<HTMLElement>('[data-project-name]'),
  fileList: must<HTMLUListElement>('[data-file-list]'),
  exampleSelect: must<HTMLSelectElement>('[data-example-select]'),
  activeFile: must<HTMLElement>('[data-active-file]'),
  cursor: must<HTMLElement>('[data-cursor]'),
  editor: must<HTMLElement>('[data-editor]'),
  editorPane: must<HTMLElement>('[data-editor-pane]'),
  outputPane: must<HTMLElement>('[data-output-pane]'),
  output: must<HTMLElement>('[data-output]'),
  diagnostics: must<HTMLElement>('[data-diagnostics]'),
  stdin: must<HTMLTextAreaElement>('[data-stdin]'),
  run: must<HTMLButtonElement>('[data-run]'),
  stop: must<HTMLButtonElement>('[data-stop]'),
  format: must<HTMLButtonElement>('[data-format]'),
  download: must<HTMLButtonElement>('[data-download]'),
  share: must<HTMLButtonElement>('[data-share]'),
  settings: must<HTMLButtonElement>('[data-settings]'),
  clear: must<HTMLButtonElement>('[data-clear]'),
  newFile: must<HTMLButtonElement>('[data-new-file]'),
  runtimeBadge: must<HTMLElement>('[data-runtime-badge]'),
  runStatus: must<HTMLElement>('[data-run-status]'),
  split: must<HTMLElement>('[data-split]'),
  resizer: must<HTMLElement>('[data-resizer]'),
  settingsDialog: must<HTMLDialogElement>('[data-settings-dialog]'),
  shareDialog: must<HTMLDialogElement>('[data-share-dialog]'),
  shareInput: must<HTMLInputElement>('[data-share-input]'),
  shareCopy: must<HTMLButtonElement>('[data-share-copy]'),
  shareNote: must<HTMLElement>('[data-share-note]'),
  settingsForm: must<HTMLFormElement>('[data-settings-form]'),
  fontRange: must<HTMLInputElement>('[data-setting-font]'),
  fontValue: must<HTMLElement>('[data-setting-font-value]'),
  wrapToggle: must<HTMLInputElement>('[data-setting-wrap]'),
  tabSelect: must<HTMLSelectElement>('[data-setting-tab]'),
};

const wrapCompartment = new Compartment();
const tabCompartment = new Compartment();

const editorTheme = EditorView.theme(
  {
    '&': { backgroundColor: 'transparent', color: 'var(--sl-color-gray-1)', height: '100%' },
    '.cm-scroller': { fontFamily: 'var(--sl-font-mono)', lineHeight: '1.7', overflow: 'auto' },
    '.cm-content': { fontFamily: 'var(--sl-font-mono)', fontSize: 'var(--pg-font-size, 14px)', caretColor: 'var(--ct-pink)', padding: '1rem 0' },
    '.cm-gutters': { backgroundColor: 'transparent', color: 'var(--sl-color-gray-4)', border: 'none', paddingLeft: '0.4rem' },
    '.cm-activeLine': { backgroundColor: 'color-mix(in srgb, var(--sl-color-gray-5) 14%, transparent)' },
    '.cm-activeLineGutter': { backgroundColor: 'transparent', color: 'var(--sl-color-gray-2)' },
    '.cm-selectionBackground, .cm-content ::selection': { backgroundColor: 'color-mix(in srgb, var(--ct-mauve) 28%, transparent) !important' },
    '.cm-cursor, .cm-dropCursor': { borderLeftColor: 'var(--ct-pink)' },
    '.cm-tooltip': { backgroundColor: 'var(--sl-color-bg-nav)', border: '1px solid var(--sl-color-hairline-light)', color: 'var(--sl-color-gray-1)' },
    '.cm-panels': { backgroundColor: 'var(--sl-color-bg-nav)', color: 'var(--sl-color-gray-1)' },
    '.cm-searchMatch': { backgroundColor: 'color-mix(in srgb, var(--ct-yellow) 30%, transparent)' },
    '.cm-searchMatch.cm-searchMatch-selected': { backgroundColor: 'color-mix(in srgb, var(--ct-yellow) 50%, transparent)' },
    '.cm-foldPlaceholder': { backgroundColor: 'var(--sl-color-bg-nav)', border: '1px solid var(--sl-color-hairline-light)', color: 'var(--sl-color-gray-3)' },
  },
  { dark: false },
);

function buildExtensions() {
  return [
    basicSetup,
    camelthonLanguage,
    editorTheme,
    EditorState.tabSize.of(settings.tabSize),
    EditorState.allowMultipleSelections.of(true),
    wrapCompartment.of(settings.wordWrap ? EditorView.lineWrapping : []),
    tabCompartment.of(EditorState.tabSize.of(settings.tabSize)),
    keymap.of([
      { key: 'Mod-Enter', run: () => { void runProject(); return true; } },
      { key: 'Mod-Shift-f', run: () => { doFormat(); return true; } },
    ]),
    EditorView.updateListener.of((update) => {
      if (update.docChanged) {
        const file = project.files.find((f) => f.path === activePath);
        if (file) file.content = update.state.doc.toString();
        schedulePersist();
      }
      if (update.selectionSet || update.docChanged) updateCursor(update.state);
    }),
  ];
}

const editor = new EditorView({
  state: EditorState.create({ doc: getActiveFile()?.content ?? '', extensions: buildExtensions() }),
  parent: els.editor,
});

function getActiveFile() {
  return project.files.find((f) => f.path === activePath);
}

function updateCursor(state: EditorState): void {
  const head = state.selection.main.head;
  const line = state.doc.lineAt(head);
  els.cursor.textContent = `Ln ${line.number}, Col ${head - line.from + 1}`;
}

function schedulePersist(): void {
  window.clearTimeout(saveTimer);
  saveTimer = window.setTimeout(persist, 400);
}

function persist(): void {
  try {
    localStorage.setItem(STORAGE_PROJECT, encodeProject(project));
  } catch {}
}

function setActiveFile(path: string): void {
  const file = project.files.find((f) => f.path === path);
  if (!file) return;
  const current = project.files.find((f) => f.path === activePath);
  if (current && editor) current.content = editor.state.doc.toString();
  activePath = path;
  editor.setState(EditorState.create({ doc: file.content, extensions: buildExtensions() }));
  els.activeFile.textContent = path;
  renderFiles();
  schedulePersist();
  editor.focus();
}

function renderFiles(): void {
  els.fileList.replaceChildren();
  for (const file of project.files) {
    const li = document.createElement('li');
    li.className = 'pg-file' + (file.path === activePath ? ' is-active' : '');
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'pg-file-btn';
    btn.title = file.path;
    const icon = document.createElement('span');
    icon.className = 'pg-file-icon';
    icon.textContent = file.path.endsWith('.cmltn') ? '◈' : '·';
    const name = document.createElement('span');
    name.textContent = file.path;
    btn.append(icon, name);
    btn.addEventListener('click', () => setActiveFile(file.path));
    li.append(btn);
    if (project.files.length > 1) {
      const del = document.createElement('button');
      del.type = 'button';
      del.className = 'pg-file-del';
      del.textContent = '×';
      del.title = `Remove ${file.path}`;
      del.setAttribute('aria-label', `Remove ${file.path}`);
      del.addEventListener('click', (event) => {
        event.stopPropagation();
        removeFile(file.path);
      });
      li.append(del);
    }
    els.fileList.append(li);
  }
  els.projectName.textContent = project.name;
}

function removeFile(path: string): void {
  if (project.files.length <= 1) return;
  const idx = project.files.findIndex((f) => f.path === path);
  if (idx === -1) return;
  project.files.splice(idx, 1);
  if (project.entry === path) project.entry = project.files[0].path;
  if (activePath === path) {
    activePath = project.entry === path ? project.files[0].path : project.entry;
    if (!project.files.some((f) => f.path === activePath)) activePath = project.files[0].path;
    const file = project.files.find((f) => f.path === activePath)!;
    editor.setState(EditorState.create({ doc: file.content, extensions: buildExtensions() }));
    els.activeFile.textContent = activePath;
  }
  renderFiles();
  schedulePersist();
}

function addFile(): void {
  const suggested = nextFileName(project);
  const input = window.prompt('New file path (relative to project root):', suggested);
  if (input === null) return;
  const path = sanitizePath(input);
  if (!path) {
    window.alert('Enter a valid relative path, for example lib/helpers.cmltn');
    return;
  }
  if (project.files.some((f) => f.path === path)) {
    window.alert(`${path} already exists.`);
    return;
  }
  project.files.push({ path, content: `# ${path}\n\n` });
  project.files.sort((a, b) => a.path.localeCompare(b.path));
  setActiveFile(path);
}

function loadExample(index: number): void {
  const example = examples[index];
  if (!example) return;
  project = cloneProject(example);
  activePath = project.entry;
  const file = getActiveFile()!;
  editor.setState(EditorState.create({ doc: file.content, extensions: buildExtensions() }));
  els.activeFile.textContent = activePath;
  els.output.replaceChildren();
  els.diagnostics.replaceChildren();
  els.runStatus.textContent = '';
  renderFiles();
  persist();
}

function setOutputLine(text: string, cls = ''): void {
  const line = document.createElement('div');
  line.className = `pg-out-line ${cls}`.trim();
  line.textContent = text;
  els.output.append(line);
}

function renderDiagnostics(diagnostics: Diagnostic[]): void {
  els.diagnostics.replaceChildren();
  if (diagnostics.length === 0) {
    const p = document.createElement('p');
    p.className = 'pg-empty';
    p.textContent = 'No diagnostics.';
    els.diagnostics.append(p);
    return;
  }
  const list = document.createElement('ul');
  list.className = 'pg-diag-list';
  for (const d of diagnostics) {
    const li = document.createElement('li');
    li.className = `pg-diag pg-diag--${d.kind}`;
    if (d.file) {
      const loc = document.createElement('span');
      loc.className = 'pg-diag-loc';
      loc.textContent = d.line ? `${d.file}:${d.line}` : d.file;
      li.append(loc);
    }
    const msg = document.createElement('span');
    msg.textContent = d.message;
    li.append(msg);
    list.append(li);
  }
  els.diagnostics.append(list);
}

let runToken = 0;

async function runProject(): Promise<void> {
  if (runtime.state === 'running') return;
  const current = project.files.find((f) => f.path === activePath);
  if (current) current.content = editor.state.doc.toString();

  const token = ++runToken;
  els.run.disabled = true;
  els.stop.disabled = runtime.state !== 'ready';
  els.runStatus.textContent = 'Running…';
  els.runStatus.dataset.state = 'running';

  els.output.replaceChildren();
  setOutputLine(`$ cln run ${project.entry}`, 'pg-out-cmd');

  const started = performance.now();
  const result = await runtime.run({
    project: { name: project.name, entry: project.entry, files: project.files.map((f) => ({ ...f })) },
    entry: project.entry,
    stdin: els.stdin.value,
    args: [],
  });
  if (token !== runToken) return;

  if (result.stdout) {
    for (const line of result.stdout.replace(/\n$/, '').split('\n')) setOutputLine(line);
  }
  if (result.stderr) {
    for (const line of result.stderr.split('\n')) setOutputLine(line, 'pg-out-err');
  }
  if (!result.stdout && !result.stderr) setOutputLine('(no output)', 'pg-out-muted');

  const elapsed = Math.max(result.durationMs, Math.round(performance.now() - started));
  setOutputLine(
    result.exitCode === null ? `— not executed in ${elapsed} ms` : `— exit ${result.exitCode} in ${elapsed} ms`,
    'pg-out-meta',
  );
  renderDiagnostics(result.diagnostics);
  els.runStatus.textContent = result.exitCode === null ? 'Execution unavailable' : `Exit ${result.exitCode}`;
  els.runStatus.dataset.state = result.exitCode === null ? 'unavailable' : result.ok ? 'ok' : 'error';
  els.run.disabled = false;
  els.stop.disabled = true;
}

function doFormat(): void {
  const current = project.files.find((f) => f.path === activePath);
  if (!current) return;
  const formatted = formatSource(editor.state.doc.toString(), settings.tabSize);
  if (formatted === editor.state.doc.toString()) {
    els.runStatus.textContent = 'Already formatted';
    els.runStatus.dataset.state = 'ok';
    return;
  }
  const doc = editor.state.doc;
  editor.dispatch({
    changes: { from: 0, to: doc.length, insert: formatted },
    selection: { anchor: 0 },
  });
  current.content = formatted;
  schedulePersist();
  els.runStatus.textContent = 'Formatted editor';
  els.runStatus.dataset.state = 'ok';
}

function clearOutput(): void {
  els.output.replaceChildren();
  els.diagnostics.replaceChildren();
  els.runStatus.textContent = '';
  delete els.runStatus.dataset.state;
}

function applySettings(): void {
  els.editor.style.setProperty('--pg-font-size', `${settings.fontSize}px`);
  editor.dispatch({
    effects: [
      wrapCompartment.reconfigure(settings.wordWrap ? EditorView.lineWrapping : []),
      tabCompartment.reconfigure(EditorState.tabSize.of(settings.tabSize)),
    ],
  });
  try {
    localStorage.setItem(STORAGE_SETTINGS, JSON.stringify(settings));
  } catch {}
}

function openSettings(): void {
  els.fontRange.value = String(settings.fontSize);
  els.fontValue.textContent = `${settings.fontSize}px`;
  els.wrapToggle.checked = settings.wordWrap;
  els.tabSelect.value = String(settings.tabSize);
  els.settingsDialog.showModal();
}

function openShare(): void {
  let url = '';
  try {
    url = buildShareUrl(project);
  } catch {
    url = '';
  }
  if (!url) {
    els.shareNote.textContent = 'Could not create a share link. Download the project instead.';
    els.shareNote.dataset.state = 'error';
    els.shareInput.value = '';
    els.shareCopy.disabled = true;
    els.shareDialog.showModal();
    return;
  }
  els.shareNote.dataset.state = '';
  els.shareNote.textContent = `Share links store the project in the URL fragment. Length: ${url.length} characters.`;
  els.shareInput.value = url;
  els.shareCopy.disabled = false;
  history.replaceState(null, '', url);
  els.shareDialog.showModal();
  els.shareInput.select();
}

function setupSplitter(): void {
  let stored = NaN;
  try { stored = Number(localStorage.getItem(STORAGE_SPLIT)); } catch {}
  if (Number.isFinite(stored) && stored >= 20 && stored <= 85) {
    els.split.style.setProperty('--pg-editor-h', `${stored}%`);
  }
  let dragging = false;
  const move = (event: PointerEvent) => {
    if (!dragging) return;
    const rect = els.split.getBoundingClientRect();
    const ratio = Math.min(0.85, Math.max(0.2, (event.clientY - rect.top) / rect.height));
    els.split.style.setProperty('--pg-editor-h', `${(ratio * 100).toFixed(1)}%`);
  };
  const stop = () => {
    if (!dragging) return;
    dragging = false;
    document.body.classList.remove('pg-resizing');
    const value = parseFloat(els.split.style.getPropertyValue('--pg-editor-h'));
    if (Number.isFinite(value)) localStorage.setItem(STORAGE_SPLIT, String(value));
  };
  els.resizer.addEventListener('pointerdown', (event) => {
    dragging = true;
    document.body.classList.add('pg-resizing');
    els.resizer.setPointerCapture(event.pointerId);
    event.preventDefault();
  });
  els.resizer.addEventListener('pointermove', move);
  els.resizer.addEventListener('pointerup', stop);
  els.resizer.addEventListener('pointercancel', stop);
  els.resizer.addEventListener('keydown', (event) => {
    if (event.key !== 'ArrowUp' && event.key !== 'ArrowDown') return;
    event.preventDefault();
    const rect = els.split.getBoundingClientRect();
    const current = parseFloat(els.split.style.getPropertyValue('--pg-editor-h')) || 58;
    const delta = event.key === 'ArrowUp' ? -3 : 3;
    const next = Math.min(85, Math.max(20, current + delta));
    els.split.style.setProperty('--pg-editor-h', `${next}%`);
    localStorage.setItem(STORAGE_SPLIT, String(next));
    void rect;
  });
}

function setupTabs(): void {
  const tabs = Array.from(document.querySelectorAll<HTMLButtonElement>('[data-tab]'));
  const panels = Array.from(document.querySelectorAll<HTMLElement>('[data-panel]'));
  for (const tab of tabs) {
    tab.addEventListener('click', () => {
      const name = tab.dataset.tab;
      for (const t of tabs) t.setAttribute('aria-selected', String(t === tab));
      for (const p of panels) p.hidden = p.dataset.panel !== name;
    });
  }
}

function setupRuntimeBadge(): void {
  els.runtimeBadge.textContent = `Execution engine: ${runtime.state}`;
  els.runtimeBadge.dataset.state = runtime.state;
  els.runtimeBadge.title = runtime.detail;
  if (runtime.state !== 'ready') {
    els.run.title = runtime.detail;
  }
}

function setupExamples(): void {
  const placeholder = document.createElement('option');
  placeholder.value = '';
  placeholder.textContent = 'Choose an example…';
  els.exampleSelect.append(placeholder);
  examples.forEach((example, index) => {
    const opt = document.createElement('option');
    opt.value = String(index);
    opt.textContent = example.name;
    els.exampleSelect.append(opt);
  });
  els.exampleSelect.addEventListener('change', () => {
    const value = els.exampleSelect.value;
    if (value === '') return;
    loadExample(Number(value));
    els.exampleSelect.value = '';
  });
}

els.run.addEventListener('click', () => void runProject());
els.stop.addEventListener('click', () => {
  runtime.stop();
  els.stop.disabled = true;
  els.run.disabled = false;
  els.runStatus.textContent = 'Stopped';
});
els.format.addEventListener('click', doFormat);
els.download.addEventListener('click', () => downloadProject(project));
els.share.addEventListener('click', openShare);
els.settings.addEventListener('click', openSettings);
els.clear.addEventListener('click', clearOutput);
els.newFile.addEventListener('click', addFile);

els.shareCopy.addEventListener('click', async () => {
  try {
    await navigator.clipboard.writeText(els.shareInput.value);
    els.shareCopy.textContent = 'Copied';
    setTimeout(() => (els.shareCopy.textContent = 'Copy link'), 1500);
  } catch {
    els.shareInput.select();
  }
});

els.fontRange.addEventListener('input', () => {
  els.fontValue.textContent = `${els.fontRange.value}px`;
});

els.settingsForm.addEventListener('submit', () => {
  settings = {
    fontSize: clampNumber(els.fontRange.value, 12, 22, 14),
    wordWrap: els.wrapToggle.checked,
    tabSize: [2, 4, 8].includes(Number(els.tabSelect.value)) ? Number(els.tabSelect.value) : 4,
  };
  applySettings();
});

must<HTMLButtonElement>('[data-settings-cancel]').addEventListener('click', () => {
  els.settingsDialog.close();
});

window.addEventListener('hashchange', () => {
  const shared = projectFromHash(window.location.hash);
  if (!shared) return;
  project = shared;
  activePath = project.entry;
  const file = getActiveFile()!;
  editor.setState(EditorState.create({ doc: file.content, extensions: buildExtensions() }));
  els.activeFile.textContent = activePath;
  renderFiles();
  persist();
});

window.addEventListener('beforeunload', () => {
  const file = project.files.find((f) => f.path === activePath);
  if (file) file.content = editor.state.doc.toString();
  persist();
});

setupRuntimeBadge();
setupExamples();
setupTabs();
setupSplitter();
applySettings();
renderFiles();
updateCursor(editor.state);
setOutputLine('Camelthon Playground', 'pg-out-title');
setOutputLine(runtime.detail, 'pg-out-err');
setOutputLine('The editor, multi-file projects, examples, download and share work in this build.', 'pg-out-muted');
renderDiagnostics([
  { kind: 'info', message: 'Execution is disabled because no browser runtime is bundled. Use cln locally to run projects.' },
]);
els.editor.style.setProperty('--pg-font-size', `${settings.fontSize}px`);
