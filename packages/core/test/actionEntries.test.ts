import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { isActionEntry, isActionStream, withoutActionEntries } from '../src/addon/actionEntries'
import { normalizeStreamsResponse } from '../src/addon/normalize'

/*
 * The shared vectors (test/vectors/action-entries.json) hold the rule both
 * this package and the C++ app must follow; see their `about` line.
 */
interface EntryCase {
  name: string
  id: string
  title: string | null
  action: boolean
}

interface StreamCase {
  name: string
  url?: string
  label?: string
  title?: string
  description?: string
  action: boolean
}

const vectors = JSON.parse(readFileSync(new URL('./vectors/action-entries.json', import.meta.url), 'utf8')) as {
  entries: EntryCase[]
  streams: StreamCase[]
}

test('catalog entries are told apart from titles', () => {
  for (const entry of vectors.entries) {
    assert.equal(isActionEntry({ id: entry.id, name: entry.title ?? undefined }), entry.action, entry.name)
  }
})

test('entries that are actions never reach a row', () => {
  assert.deepEqual(
    withoutActionEntries([
      { id: 'dlacmecloud', name: '\u{1F5D1}️\u{1F4A9} Delete all files' },
      { id: 'tt1', name: 'Minions & Monsters' },
    ]).map((meta) => meta.id),
    ['tt1'],
  )
})

test('a stream that would delete is never offered, however it is labelled', () => {
  for (const stream of vectors.streams) {
    const { name: caseName, label, action, ...fields } = stream
    assert.equal(isActionStream({ ...fields, ...(label === undefined ? {} : { name: label }) }), action, caseName)
  }
})

test('addon streams are filtered as they are read', () => {
  const streams = normalizeStreamsResponse({
    streams: [
      { url: 'https://cdn.test/film.mkv', name: 'Film' },
      { url: 'https://mf.test/streaming_provider/s/delete_all_watchlist?provider=acmecloud', name: 'AcmeCloud' },
    ],
  })
  assert.deepEqual(
    streams.map((stream) => stream.url),
    ['https://cdn.test/film.mkv'],
  )
})
