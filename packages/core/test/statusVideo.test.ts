import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { probeStatusVideo, statusVideoKind, type PlaybackAnswer } from '../src/addon/statusVideo'

const ADDON = { bySize: true }
const GB = 1024 * 1024 * 1024

/*
 * The shared vectors (test/vectors/status-video.json) hold the rule both this
 * package and the C++ app must follow; see their `about` line.
 */
interface AnswerCase {
  name: string
  url: string
  contentType: string | null
  totalBytes: number | null
  bySize: boolean
  videoSize?: number
  kind: string | null
}

const vectors = JSON.parse(readFileSync(new URL('./vectors/status-video.json', import.meta.url), 'utf8')) as {
  answers: AnswerCase[]
}

test('an answer is a status clip, or the title, by where the link ended up', () => {
  for (const { name, url, contentType, totalBytes, bySize, videoSize, kind } of vectors.answers) {
    const answer: PlaybackAnswer = { url, contentType, totalBytes }
    assert.equal(statusVideoKind(answer, { bySize, videoSize }), kind, name)
  }
})

function fakeFetch(res: Response, finalUrl: string, seen: RequestInit[] = []): typeof fetch {
  return (async (_input: RequestInfo | URL, init?: RequestInit) => {
    seen.push(init ?? {})
    Object.defineProperty(res, 'url', { value: finalUrl })
    return res
  }) as typeof fetch
}

test('the probe asks for one byte and reads where the link ended up', async () => {
  const seen: RequestInit[] = []
  const res = new Response('x', { status: 206, headers: { 'content-type': 'video/mp4', 'content-range': 'bytes 0-0/118743' } })
  const kind = await probeStatusVideo('https://halo.example/play/t', fakeFetch(res, 'https://acmestreams.example/videos/downloading_v3.mp4', seen), { bySize: true, timeoutMs: 1000 })
  assert.equal(kind, 'downloading')
  assert.deepEqual(seen[0]?.headers, { Range: 'bytes=0-0' })
  assert.equal(seen[0]?.signal?.aborted, true, 'the request is dropped once the headers are in')
})

test('the probe takes the size from Content-Range, never a ranged Content-Length', async () => {
  const big = new Response('x', { status: 206, headers: { 'content-type': 'video/mp4', 'content-range': 'bytes 0-0/3000000000', 'content-length': '1' } })
  assert.equal(await probeStatusVideo('https://a.example/p', fakeFetch(big, 'https://cdn.example/f'), { bySize: true, timeoutMs: 1000 }), null)
  const whole = new Response('x', { status: 200, headers: { 'content-type': 'video/mp4', 'content-length': '500000' } })
  assert.equal(await probeStatusVideo('https://a.example/p', fakeFetch(whole, 'https://cdn.example/f'), { bySize: true, timeoutMs: 1000 }), 'unknown')
})

test('the probe fails open', async () => {
  const failing = (async () => {
    throw new Error('offline')
  }) as typeof fetch
  assert.equal(await probeStatusVideo('https://a.example/p', failing, { bySize: true, timeoutMs: 1000 }), null)
  const refused = new Response('no', { status: 502 })
  assert.equal(await probeStatusVideo('https://a.example/p', fakeFetch(refused, 'https://slate.elfhosted.com/x'), { bySize: true, timeoutMs: 1000 }), null)
  const hanging = ((_input: RequestInfo | URL, init?: RequestInit) =>
    new Promise((_resolve, reject) => init?.signal?.addEventListener('abort', () => reject(new Error('aborted'))))) as typeof fetch
  assert.equal(await probeStatusVideo('https://a.example/p', hanging, { bySize: true, timeoutMs: 20 }), null)
})
