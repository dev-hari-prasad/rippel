// Welcome-screen headline, with a handwritten "really" inserted
// proofreader-style before "fun": a small caret in the gap points up at the
// word written above the line.
export const WELCOME_LINES: [string, string] = ['The fun browser', 'that gets stuff done.'];
export const SCRIBBLE_WORD = 'really';
export const SCRIBBLE_AT = { line: 0, before: 'fun' } as const;
