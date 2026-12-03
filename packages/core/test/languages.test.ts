import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { languageCodeVariants, languageLabel, languageMatches, LANGUAGE_OPTIONS } from '../src/subtitles/languages'

/*
 * The shared vectors (test/vectors/languages.json) hold the rule both this
 * package and the C++ app must follow; see their `about` line.
 */
const vectors = JSON.parse(readFileSync(new URL('./vectors/languages.json', import.meta.url), 'utf8')) as {
  labels: Array<{ code: string; label: string }>
  options: string[]
  matches: Array<{ tag: string; preferred: string; match: boolean }>
  variants: Array<{ code: string; variants: string[] }>
}

test('a code reads as its label, and an unknown one as itself', () => {
  for (const { code, label } of vectors.labels) assert.equal(languageLabel(code), label, JSON.stringify(code))
})

test('the preference pickers list one entry per language, in order', () => {
  assert.deepEqual(
    LANGUAGE_OPTIONS.map((option) => option.code),
    vectors.options,
  )
})

test('a track matches a preference however either side spells the language', () => {
  for (const { tag, preferred, match } of vectors.matches) {
    assert.equal(languageMatches(tag, preferred), match, `${tag} / ${preferred}`)
  }
})

test('a preference lists every spelling of its language, its own first', () => {
  for (const { code, variants } of vectors.variants) {
    assert.deepEqual(languageCodeVariants(code), variants, JSON.stringify(code))
  }
})
