import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { providedAddons, transportUrlDigest, type ProvidingCandidate } from '../src/addon/provided'

/*
 * The shared vectors (test/vectors/provided-addons.json) hold the rule this
 * package, the Kotlin app and the C++ app must follow; see their `about` line.
 */
interface ProvidedCase {
  name: string
  addons: ProvidingCandidate[]
  provided: Record<string, string>
}

const vectors = JSON.parse(readFileSync(new URL('./vectors/provided-addons.json', import.meta.url), 'utf8')) as {
  digests: Record<string, string>
  cases: ProvidedCase[]
}

test('addresses hash to the published digests', async () => {
  for (const [url, digest] of Object.entries(vectors.digests)) {
    assert.equal(await transportUrlDigest(url), digest, url)
  }
})

test('add-ons another installed add-on provides', async () => {
  for (const { name, addons, provided } of vectors.cases) {
    assert.deepEqual(Object.fromEntries(await providedAddons(addons)), provided, name)
  }
})
