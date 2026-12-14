import { HighlightStyle, StreamLanguage, syntaxHighlighting } from '@codemirror/language';
import { tags as t } from '@lezer/highlight';

const KEYWORDS = new Set([
  'val', 'var', 'if', 'ifelse', 'else', 'while', 'loop', 'return',
  'try', 'catch', 'uses', 'modded', 'and', 'or', 'not', 'true', 'false', 'null',
]);
const TYPES = new Set(['int', 'float', 'bool', 'string', 'list']);
const BUILTINS = new Set(['!print', '!printml', '!input', '!command']);

interface StreamState {
  inString: boolean;
}

const tokenTable = {
  keyword: t.keyword,
  typeName: t.typeName,
  builtin: t.atom,
  bool: t.bool,
  null: t.null,
  string: t.string,
  comment: t.comment,
  number: t.number,
  operator: t.operator,
  punctuation: t.punctuation,
  variableName: t.variableName,
  function: t.function(t.variableName),
};

const camelthonStream = StreamLanguage.define<StreamState>({
  name: 'camelthon',
  startState: () => ({ inString: false }),
  token(stream, state) {
    if (state.inString) {
      while (!stream.eol()) {
        const ch = stream.next();
        if (ch === '\\') {
          stream.next();
        } else if (ch === '"') {
          state.inString = false;
          break;
        }
      }
      return 'string';
    }

    if (stream.eatSpace()) return null;

    if (stream.match('#')) {
      stream.skipToEnd();
      return 'comment';
    }

    if (stream.match('"')) {
      state.inString = true;
      while (!stream.eol()) {
        const ch = stream.next();
        if (ch === '\\') {
          stream.next();
        } else if (ch === '"') {
          state.inString = false;
          break;
        }
      }
      return 'string';
    }

    if (stream.match(/^![A-Za-z_][A-Za-z0-9_]*/)) {
      return BUILTINS.has(stream.current()) ? 'builtin' : 'operator';
    }

    if (stream.match(/^[0-9]+(\.[0-9]+)?/)) return 'number';

    if (stream.match(/^[A-Za-z_][A-Za-z0-9_]*/)) {
      const word = stream.current();
      if (KEYWORDS.has(word)) {
        if (word === 'true' || word === 'false') return 'bool';
        if (word === 'null') return 'null';
        return 'keyword';
      }
      if (TYPES.has(word)) return 'typeName';
      if (stream.peek() === '(') return 'function';
      return 'variableName';
    }

    if (stream.match(/^(==|!=|<=|>=|«=|»=|«|»)/)) return 'operator';
    if (stream.match(/^[+\-*/%=<>]/)) return 'operator';

    const ch = stream.next();
    if (ch && '(){}[],;:.'.includes(ch)) return 'punctuation';
    return null;
  },
  tokenTable,
  languageData: {
    commentTokens: { line: '#' },
    closeBrackets: { brackets: ['(', '[', '{', '"'] },
    indentOnInput: /^\s*(?:\{|\}|\(|\[)/,
  },
});

const camelthonHighlight = HighlightStyle.define([
  { tag: t.keyword, color: 'var(--ct-mauve)' },
  { tag: t.typeName, color: 'var(--ct-teal)' },
  { tag: t.atom, color: 'var(--ct-pink)', fontWeight: '600' },
  { tag: t.bool, color: 'var(--ct-yellow)' },
  { tag: t.null, color: 'var(--ct-yellow)' },
  { tag: t.string, color: 'var(--ct-green)' },
  { tag: t.comment, color: 'var(--sl-color-gray-4)', fontStyle: 'italic' },
  { tag: t.number, color: 'var(--ct-yellow)' },
  { tag: t.function(t.variableName), color: 'var(--ct-blue)' },
  { tag: t.operator, color: 'var(--ct-pink)' },
  { tag: t.punctuation, color: 'var(--sl-color-gray-3)' },
  { tag: t.variableName, color: 'var(--sl-color-gray-1)' },
]);

export const camelthonLanguage = [
  camelthonStream,
  syntaxHighlighting(camelthonHighlight),
];
