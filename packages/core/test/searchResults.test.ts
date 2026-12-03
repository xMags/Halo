import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import type { MetaPreview } from '../src/index'
import {
  byRelevance,
  fillMissingDetails,
  foldedText,
  hasNoPoster,
  isImdbId,
  isProductCodeName,
  mergeCopies,
  nameRelevance,
  releaseYear,
  titleIdentities,
  uniqueMetas,
  withYearOutOfName,
} from '../src/search/results'

// The rest of the shared search rules are held to test/vectors/search-board.json (searchBoard.test.ts).
// These are held to test/vectors/search-results.json, which the C++ app reads too.

type Meta = Record<string, unknown>

const vectors = JSON.parse(readFileSync(new URL('./vectors/search-results.json', import.meta.url), 'utf8')) as {
  folded: Array<{ text: string; folded: string }>
  relevance: Array<{ name: string; query: string; relevance: number }>
  byRelevance: { query: string; names: string[]; order: string[] }
  releaseYear: Array<{ info: string | null; year: string | null }>
  identities: Array<{ meta: Meta; identities: string[] }>
  yearOutOfName: Array<{ meta: Meta; result: Meta }>
  noPoster: Array<{ meta: Meta; none: boolean }>
  productCodes: Array<{ name: string; code: boolean }>
  imdbIds: Array<{ id: string; imdb: boolean }>
  copies: Array<{ name: string; kept: Meta; other: Meta; merged: Meta; filled: Meta }>
  unique: Array<{ metas: Array<{ id: string; type: string }>; unique: string[] }>
}

test('text is folded to lower case without accents', () => {
  for (const { text, folded } of vectors.folded) assert.equal(foldedText(text), folded, JSON.stringify(text))
})

test('a name answers a query better the closer it is', () => {
  for (const { name, query, relevance } of vectors.relevance) {
    assert.equal(nameRelevance(name, query), relevance, `${name} | ${query}`)
  }
})

test('titles come best-named first, each level keeping the add-ons order', () => {
  const { query, names, order } = vectors.byRelevance
  const metas = names.map((name, index) => ({ name, key: String(index) }))
  assert.deepEqual(byRelevance(metas, query).map((meta) => meta.key), order)
})

test('the release year is the first four-digit run', () => {
  for (const { info, year } of vectors.releaseYear) assert.equal(releaseYear(info ?? undefined), year, String(info))
})

test('a title is known by its id, its IMDb id and its name with its year', () => {
  for (const { meta, identities } of vectors.identities) assert.deepEqual(titleIdentities(meta as never), identities)
})

test('a year in a name moves to the release line', () => {
  for (const { meta, result } of vectors.yearOutOfName) assert.deepEqual(withYearOutOfName(meta as never), result)
})

test('a poster that is not one is told from one', () => {
  for (const { meta, none } of vectors.noPoster) assert.equal(hasNoPoster(meta as never), none, JSON.stringify(meta))
})

test('studio product codes and IMDb ids are recognised', () => {
  for (const { name, code } of vectors.productCodes) assert.equal(isProductCodeName(name), code, name)
  for (const { id, imdb } of vectors.imdbIds) assert.equal(isImdbId(id), imdb, id)
})

test('two copies of a title become one', () => {
  for (const { name, kept, other, merged, filled } of vectors.copies) {
    assert.deepEqual(mergeCopies(kept as never, other as never), merged, name)
    assert.deepEqual(fillMissingDetails(kept as never, other as never), filled, name)
  }
})

test('a catalog that lists a title twice shows it once', () => {
  for (const { metas, unique } of vectors.unique) {
    assert.deepEqual(uniqueMetas(metas as MetaPreview[]).map((m) => `${m.type}:${m.id}`), unique)
  }
})
