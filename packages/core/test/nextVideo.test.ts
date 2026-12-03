import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import type { MetaVideo } from '../src/index'
import { nextVideo } from '../src/addon/nextVideo'

/*
 * The shared vectors (test/vectors/next-video.json) hold the rule both this
 * package and the C++ app must follow; see their `about` line.
 */
interface NextCase {
  name: string
  videos: Array<Partial<MetaVideo> & { id: string }>
  current: string
  now: number
  next: string | null
}

const vectors = JSON.parse(readFileSync(new URL('./vectors/next-video.json', import.meta.url), 'utf8')) as {
  cases: NextCase[]
}

test('the episode after the current one, in playback order', () => {
  for (const { name, videos, current, now, next } of vectors.cases) {
    assert.equal(nextVideo(videos as MetaVideo[], current, now)?.id ?? null, next, name)
  }
})
