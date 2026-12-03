import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { hasIdentifyingFilename, parseStreamInfo, qualityRank, qualityResolution, qualityTier } from '../src/sources/streamInfo'
import type { Quality, StreamInfo } from '../src/sources/streamInfo'

/*
 * The shared vectors (test/vectors/stream-info.json) hold the rule both this
 * package and the C++ app must follow; see their `about` line.
 */
const vectors = JSON.parse(readFileSync(new URL('./vectors/stream-info.json', import.meta.url), 'utf8')) as {
  streams: Array<{ name: string; stream: Record<string, unknown>; expect: StreamInfo; identifying: boolean }>
  tiers: Array<{ quality: Quality | null; tier: string; resolution: string | null; rank: number }>
}

test('the facts of a source are read from its free text', () => {
  for (const { name, stream, expect, identifying } of vectors.streams) {
    const info = parseStreamInfo({ url: 'https://cdn.test/x', ...stream } as never)
    assert.deepEqual(info, expect, name)
    assert.equal(hasIdentifyingFilename(info), identifying, name)
  }
})

test('a quality has its tier, its pixel size and its rank', () => {
  for (const { quality, tier, resolution, rank } of vectors.tiers) {
    assert.equal(qualityTier(quality), tier, String(quality))
    assert.equal(qualityResolution(quality), resolution, String(quality))
    assert.equal(qualityRank(quality), rank, String(quality))
  }
})

test('a source size is always whole bytes, as the download engine requires', () => {
  for (const { stream, expect } of vectors.streams) {
    const { sizeBytes } = parseStreamInfo({ url: 'https://cdn.test/x', ...stream } as never)
    assert.equal(sizeBytes, expect.sizeBytes)
    if (sizeBytes !== null) assert.equal(Number.isInteger(sizeBytes), true)
  }
})
