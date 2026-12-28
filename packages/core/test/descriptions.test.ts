import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import type { Manifest } from '../src/index'
import { endAtWord } from '../src/addon/descriptions'
import { fetchCatalog, resolveMeta, type ResolvableAddon, type ResolveContext } from '../src/addon/resolve'

/*
 * The shared vectors (test/vectors/descriptions.json) hold the rule this
 * package, the C++ app and the Kotlin app must follow; see their `about` line.
 */
interface DescriptionCase {
  name: string
  text: string
  ended: string
}

const vectors = JSON.parse(readFileSync(new URL('./vectors/descriptions.json', import.meta.url), 'utf8')) as {
  descriptions: DescriptionCase[]
}
const cutOff = vectors.descriptions[0]!

const addon: ResolvableAddon = {
  id: 'a1',
  transportUrl: 'https://catalog.test/manifest.json',
  manifest: {
    id: 'catalog',
    version: '1.0.0',
    name: 'Catalog',
    resources: ['catalog', 'meta'],
    types: ['movie'],
    idPrefixes: ['tt'],
    catalogs: [],
  } as Manifest,
}

function answering(body: unknown): ResolveContext {
  return { fetch: async () => Response.json(body), timeoutMs: 2_000 }
}

test('only a description that was cut off is ended at a whole word', () => {
  assert.ok(vectors.descriptions.length > 0)
  for (const { name, text, ended } of vectors.descriptions) assert.equal(endAtWord(text), ended, name)
})

test('a catalog and a title page end cut-off descriptions', async () => {
  const film = { id: 'tt1', type: 'movie', name: 'Film', description: cutOff.text }
  const other = { id: 'tt2', type: 'movie', name: 'Other', description: null }

  const catalog = await fetchCatalog(addon, 'movie', 'top', {}, answering({ metas: [film, other] }))
  assert.deepEqual(
    catalog.metas.map((meta) => meta.description),
    [cutOff.ended, null],
  )

  const title = await resolveMeta([addon], 'movie', 'tt1', answering({ meta: film }))
  assert.deepEqual(title?.meta, { ...film, description: cutOff.ended })
})
