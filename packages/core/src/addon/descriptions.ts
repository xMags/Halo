/** Cinemeta cuts longer descriptions to 230 characters plus `...`, often inside a word. */
const CUT_LENGTH = 233
const CUT_MARK = '...'

/**
 * Ends a description that was cut off at its last whole word. The exact length
 * tells a cut one from a text that trails off on purpose.
 */
export function endAtWord(description: string): string {
  if (description.length !== CUT_LENGTH || !description.endsWith(CUT_MARK)) return description

  const lastSpace = description.lastIndexOf(' ')
  if (lastSpace <= 0) return description
  return `${description.slice(0, lastSpace)}…`
}

/** Addon output is untrusted: a description that is no text is left alone. */
export function withWholeWords<T extends { description?: unknown }>(meta: T): T {
  if (typeof meta.description !== 'string') return meta
  return { ...meta, description: endAtWord(meta.description) }
}
