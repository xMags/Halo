import { describe, expect, it } from 'vitest'
import { adminToken, authed, installGlobalAddon, installUserAddon, makeApp, mockResolveFetch } from './helpers'

const manifest = (name: string, resources: string[], catalogs: Array<{ type: string; id: string }> = []) => ({
  id: name.toLowerCase(),
  version: '1.0.0',
  name,
  resources,
  types: ['movie'],
  catalogs,
})

const mount = (routes: Record<string, Record<string, unknown> | 'fail'>) => makeApp({ safeFetch: mockResolveFetch(routes) })

describe('GET /streams', () => {
  it('aggregates playable streams, drops non-playable, and reports failures', async () => {
    const { app, db } = mount({
      'https://a.test': { 'stream/movie/tt1': { streams: [{ url: 'https://cdn.test/a.mp4' }, { infoHash: 'deadbeefdeadbeef' }] } },
      'https://b.test': { 'stream/movie/tt1': { streams: [{ infoHash: 'cafecafecafecafe' }] } },
      'https://c.test': 'fail',
    })
    const token = await adminToken()
    const aId = installUserAddon(db, 'admin', 'https://a.test/manifest.json', manifest('A', ['stream']), 0)
    installUserAddon(db, 'admin', 'https://b.test/manifest.json', manifest('B', ['stream']), 1)
    const cId = installUserAddon(db, 'admin', 'https://c.test/manifest.json', manifest('C', ['stream']), 2)

    const res = await app.request('/streams?type=movie&videoId=tt1', authed(token))
    const body = (await res.json()) as {
      results: Array<{ addon: { id: string; name: string; transportUrl?: string }; streams: unknown[] }>
      errors: Array<{ id: string }>
    }
    // A has one playable stream; B is omitted (only a torrent); C failed.
    expect(body.results).toHaveLength(1)
    expect(body.results[0]!.addon).toEqual({ id: aId, name: 'A' })
    expect(body.results[0]!.streams).toHaveLength(1)
    expect(body.errors.map((e) => e.id)).toEqual([cId])
  })

  type RankedBody = {
    results: Array<{ addon: { id: string }; streams: Array<{ url: string; halo?: { rank: number; fit: string } }> }>
  }

  const rankingSetup = async () => {
    const { app, db } = mount({
      'https://a.test': {
        'stream/movie/tt1': {
          streams: [
            { url: 'https://cdn.test/remux.mkv', title: 'Film.2160p.Remux [RD+] 60 GB' },
            { url: 'https://cdn.test/hd.mkv', title: 'Film.720p 1 GB' },
          ],
        },
      },
      'https://b.test': {
        'stream/movie/tt1': {
          streams: [
            { url: 'https://cdn.test/web.mkv', title: 'Film.2160p.WEB [RD+] 10 GB' },
            { url: 'https://cdn.test/fhd.mkv', title: 'Film.1080p [RD+] 5 GB' },
          ],
        },
      },
    })
    const token = await adminToken()
    const aId = installUserAddon(db, 'admin', 'https://a.test/manifest.json', manifest('A', ['stream']), 0)
    const bId = installUserAddon(db, 'admin', 'https://b.test/manifest.json', manifest('B', ['stream']), 1)
    return { app, token, aId, bId }
  }

  it('ranks every stream across addons for the device described, keeping the grouping as it was', async () => {
    const { app, token, aId, bId } = await rankingSetup()
    // Two hours on a 20 Mbps line: a 14 Mbps budget the 60 GB remux exceeds.
    const res = await app.request('/streams?type=movie&videoId=tt1&lineMbps=20&runtimeSeconds=7200', authed(token))
    expect(res.status).toBe(200)
    const body = (await res.json()) as RankedBody
    expect(body.results.map((group) => [group.addon.id, group.streams.map((stream) => stream.url)])).toEqual([
      [aId, ['https://cdn.test/remux.mkv', 'https://cdn.test/hd.mkv']],
      [bId, ['https://cdn.test/web.mkv', 'https://cdn.test/fhd.mkv']],
    ])
    expect(body.results.flatMap((group) => group.streams.map((stream) => stream.halo))).toEqual([
      { rank: 2, fit: 'overBudget' },
      { rank: 3, fit: 'fits' },
      { rank: 0, fit: 'fits' },
      { rank: 1, fit: 'fits' },
    ])
  })

  it('ranks with every bitrate unknown when the parameters are left out, judging sizes against two hours', async () => {
    const { app, token } = await rankingSetup()
    const body = (await (await app.request('/streams?type=movie&videoId=tt1', authed(token))).json()) as RankedBody
    // The 60 GB remux is oversized for 4K over two hours, so the 10 GB 4K file leads.
    expect(body.results.flatMap((group) => group.streams.map((stream) => stream.halo))).toEqual([
      { rank: 1, fit: 'fits' },
      { rank: 3, fit: 'fits' },
      { rank: 0, fit: 'fits' },
      { rank: 2, fit: 'fits' },
    ])
  })

  it('accepts the retired screen height from older apps and ranks as if it were absent', async () => {
    const { app, token } = await rankingSetup()
    const body = (await (await app.request('/streams?type=movie&videoId=tt1&screenHeight=1080', authed(token))).json()) as RankedBody
    expect(body.results.flatMap((group) => group.streams.map((stream) => stream.halo))).toEqual([
      { rank: 1, fit: 'fits' },
      { rank: 3, fit: 'fits' },
      { rank: 0, fit: 'fits' },
      { rank: 2, fit: 'fits' },
    ])
  })

  it('rejects ranking parameters that are not plain non-negative numbers within bounds', async () => {
    const { app, token } = await rankingSetup()
    const status = async (query: string) => (await app.request(`/streams?type=movie&videoId=tt1&${query}`, authed(token))).status
    for (const query of [
      'lineMbps=-1',
      'lineMbps=abc',
      'lineMbps=',
      'lineMbps=NaN',
      'lineMbps=Infinity',
      'lineMbps=1e3',
      'lineMbps=0x10',
      'lineMbps=100001',
      `lineMbps=${'1'.repeat(25)}`,
      'screenHeight=100001',
      'screenHeight=%201080',
      'runtimeSeconds=604801',
      'runtimeSeconds=-5',
    ]) {
      expect(await status(query), query).toBe(400)
    }
    expect(await status('lineMbps=0&screenHeight=0&runtimeSeconds=0')).toBe(200)
    expect(await status('lineMbps=87.5&screenHeight=1440&runtimeSeconds=604800')).toBe(200)
  })
})

describe('personal copies of global addons', () => {
  const DUP_URL = 'https://dup.test/manifest.json'

  it('resolves streams from the global entry only, asking the addon once', async () => {
    let streamCalls = 0
    const inner = mockResolveFetch({ 'https://dup.test': { 'stream/movie/tt1': { streams: [{ url: 'https://cdn.test/a.mp4' }] } } })
    const { app, db } = makeApp({
      safeFetch: (async (input: Parameters<typeof fetch>[0], init?: RequestInit) => {
        if (String(input instanceof Request ? input.url : input).includes('/stream/')) streamCalls += 1
        return inner(input, init)
      }) as typeof fetch,
    })
    const token = await adminToken()
    const globalId = installGlobalAddon(db, DUP_URL, manifest('Dup', ['stream']), 0)
    installUserAddon(db, 'admin', DUP_URL, manifest('Dup', ['stream']), 0)

    const body = (await (await app.request('/streams?type=movie&videoId=tt1', authed(token))).json()) as {
      results: Array<{ addon: { id: string } }>
    }
    expect(body.results.map((r) => r.addon.id)).toEqual([globalId])
    expect(streamCalls).toBe(1)
  })

  it('still answers a catalog addressed to the personal copy, for clients holding an older list', async () => {
    const { app, db } = mount({ 'https://dup.test': { 'catalog/movie/top': { metas: [{ id: 'tt1', type: 'movie', name: 'Top' }] } } })
    const token = await adminToken()
    installGlobalAddon(db, DUP_URL, manifest('Dup', ['catalog'], [{ type: 'movie', id: 'top' }]), 0)
    const copyId = installUserAddon(db, 'admin', DUP_URL, manifest('Dup', ['catalog'], [{ type: 'movie', id: 'top' }]), 0)

    const res = await app.request(`/catalog?addon=${copyId}&type=movie&id=top`, authed(token))
    expect(res.status).toBe(200)
  })
})

describe('GET /meta', () => {
  it('returns the first addon that succeeds, skipping ones that error', async () => {
    const { app, db } = mount({
      'https://a.test': {}, // supports meta but has no route -> 404 -> error
      'https://b.test': { 'meta/movie/tt1': { meta: { id: 'tt1', type: 'movie', name: 'Movie B' } } },
    })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://a.test/manifest.json', manifest('A', ['meta']), 0)
    installUserAddon(db, 'admin', 'https://b.test/manifest.json', manifest('B', ['meta']), 1)

    const res = await app.request('/meta?type=movie&id=tt1', authed(token))
    expect(res.status).toBe(200)
    expect(((await res.json()) as { meta: { name: string } }).meta.name).toBe('Movie B')
  })

  it('404s when no effective addon can describe the id', async () => {
    const { app, db } = mount({ 'https://a.test': {} })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://a.test/manifest.json', manifest('A', ['stream']), 0)
    const res = await app.request('/meta?type=movie&id=tt1', authed(token))
    expect(res.status).toBe(404)
  })
})

describe('GET /subtitles', () => {
  const HASH = 'abcdef0123456789'

  it('reflects hashMatched and forwards the hash extra', async () => {
    const { app, db } = mount({
      'https://s.test': {
        'subtitles/movie/tt1': { subtitles: [{ id: '1', url: 'https://s.test/1.srt', lang: 'eng' }] },
        [`subtitles/movie/tt1/videoHash=${HASH}`]: { subtitles: [{ id: '2', url: 'https://s.test/2.srt', lang: 'eng' }] },
      },
    })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://s.test/manifest.json', manifest('S', ['subtitles']), 0)

    const plain = (await (await app.request('/subtitles?type=movie&videoId=tt1', authed(token))).json()) as {
      results: Array<{ subtitles: Array<{ id: string }> }>
      hashMatched: boolean
    }
    expect(plain.hashMatched).toBe(false)
    expect(plain.results[0]!.subtitles[0]!.id).toBe('1')

    const hashed = (await (await app.request(`/subtitles?type=movie&videoId=tt1&videoHash=${HASH}`, authed(token))).json()) as {
      results: Array<{ subtitles: Array<{ id: string }> }>
      hashMatched: boolean
    }
    expect(hashed.hashMatched).toBe(true)
    expect(hashed.results[0]!.subtitles[0]!.id).toBe('2')
  })

  it('rejects a malformed videoHash and a non-positive videoSize', async () => {
    const { app } = mount({})
    const token = await adminToken()
    expect((await app.request('/subtitles?type=movie&videoId=tt1&videoHash=xyz', authed(token))).status).toBe(400)
    expect((await app.request('/subtitles?type=movie&videoId=tt1&videoSize=0', authed(token))).status).toBe(400)
  })
})

describe('GET /next-episode', () => {
  const seriesManifest = (name: string, resources: string[]) => ({
    id: name.toLowerCase(),
    version: '1.0.0',
    name,
    resources,
    types: ['series'],
    catalogs: [],
  })

  const META = {
    'meta/series/tt1': {
      meta: {
        id: 'tt1',
        type: 'series',
        name: 'Show',
        videos: [
          { id: 'tt1:1:1', season: 1, episode: 1 },
          { id: 'tt1:1:2', season: 1, episode: 2, title: 'The Follow-up' },
        ],
      },
    },
  }

  const setup = (streamRoutes: Record<string, unknown>) => {
    const { app, db } = mount({
      'https://meta.test': META,
      'https://str.test': streamRoutes,
      'https://other.test': {
        // A rival addon whose stream would binge-match — it must never be
        // consulted, only the addon named in the request is.
        'stream/series/tt1%3A1%3A2': { streams: [{ url: 'https://other-cdn.test/ep2.mkv', behaviorHints: { bingeGroup: 'str-1080p' } }] },
      },
    })
    return { app, db }
  }

  it('returns the next episode and the same-addon stream matching the bingeGroup', async () => {
    const { app, db } = setup({
      'stream/series/tt1%3A1%3A2': {
        streams: [
          { url: 'https://cdn.test/ep2-720p.mkv', behaviorHints: { bingeGroup: 'str-720p' } },
          { url: 'https://cdn.test/ep2-1080p.mkv', behaviorHints: { bingeGroup: 'str-1080p' } },
        ],
      },
    })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://meta.test/manifest.json', seriesManifest('Meta', ['meta']), 0)
    const strId = installUserAddon(db, 'admin', 'https://str.test/manifest.json', seriesManifest('Str', ['stream']), 1)
    installUserAddon(db, 'admin', 'https://other.test/manifest.json', seriesManifest('Other', ['stream']), 2)

    const res = await app.request(
      `/next-episode?type=series&metaId=tt1&videoId=${encodeURIComponent('tt1:1:1')}&addon=${strId}&bingeGroup=str-1080p`,
      authed(token),
    )
    expect(res.status).toBe(200)
    const body = (await res.json()) as { video: { id: string; title?: string }; stream: { url: string } | null }
    expect(body.video.id).toBe('tt1:1:2')
    expect(body.video.title).toBe('The Follow-up')
    expect(body.stream?.url).toBe('https://cdn.test/ep2-1080p.mkv')
  })

  it('returns stream null when nothing matches the bingeGroup or the match is not playable', async () => {
    const { app, db } = setup({
      'stream/series/tt1%3A1%3A2': {
        streams: [
          { url: 'https://cdn.test/ep2.mkv', behaviorHints: { bingeGroup: 'different-group' } },
          // Matching group but torrent-only — isPlayableStream must reject it.
          { infoHash: 'deadbeefdeadbeef', behaviorHints: { bingeGroup: 'str-1080p' } },
        ],
      },
    })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://meta.test/manifest.json', seriesManifest('Meta', ['meta']), 0)
    const strId = installUserAddon(db, 'admin', 'https://str.test/manifest.json', seriesManifest('Str', ['stream']), 1)

    const res = await app.request(
      `/next-episode?type=series&metaId=tt1&videoId=${encodeURIComponent('tt1:1:1')}&addon=${strId}&bingeGroup=str-1080p`,
      authed(token),
    )
    const body = (await res.json()) as { video: { id: string }; stream: unknown }
    expect(body.video.id).toBe('tt1:1:2')
    expect(body.stream).toBeNull()
  })

  it('treats an unknown addon id and a failing addon as no-match, not an error', async () => {
    const { app, db } = mount({ 'https://meta.test': META, 'https://str.test': 'fail' })
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://meta.test/manifest.json', seriesManifest('Meta', ['meta']), 0)
    const strId = installUserAddon(db, 'admin', 'https://str.test/manifest.json', seriesManifest('Str', ['stream']), 1)

    const gone = await app.request(
      `/next-episode?type=series&metaId=tt1&videoId=${encodeURIComponent('tt1:1:1')}&addon=uninstalled-id&bingeGroup=g`,
      authed(token),
    )
    expect(((await gone.json()) as { video: { id: string }; stream: unknown }).stream).toBeNull()

    const down = await app.request(
      `/next-episode?type=series&metaId=tt1&videoId=${encodeURIComponent('tt1:1:1')}&addon=${strId}&bingeGroup=g`,
      authed(token),
    )
    expect(down.status).toBe(200)
    expect(((await down.json()) as { video: { id: string }; stream: unknown }).stream).toBeNull()
  })

  it('reports the end of a series as video null', async () => {
    const { app, db } = setup({})
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://meta.test/manifest.json', seriesManifest('Meta', ['meta']), 0)
    const res = await app.request(`/next-episode?type=series&metaId=tt1&videoId=${encodeURIComponent('tt1:1:2')}`, authed(token))
    expect(res.status).toBe(200)
    expect(await res.json()).toEqual({ video: null, stream: null })
  })

  it('404s when no addon can describe the meta and validates params', async () => {
    const { app, db } = mount({})
    const token = await adminToken()
    installUserAddon(db, 'admin', 'https://meta.test/manifest.json', seriesManifest('Meta', ['stream']), 0)
    expect((await app.request('/next-episode?type=series&metaId=tt1&videoId=tt1:1:1', authed(token))).status).toBe(404)
    expect((await app.request('/next-episode?type=series&metaId=tt1', authed(token))).status).toBe(400)
    const longGroup = 'g'.repeat(513)
    expect(
      (await app.request(`/next-episode?type=series&metaId=tt1&videoId=tt1:1:1&bingeGroup=${longGroup}`, authed(token))).status,
    ).toBe(400)
  })
})

describe('GET /catalog', () => {
  const CATALOG_URL = 'https://cat.test/manifest.json'
  const setup = async () => {
    const { app, db } = mount({ 'https://cat.test': { 'catalog/movie/top': { metas: [{ id: 'tt1', type: 'movie', name: 'Top Movie' }] } } })
    const token = await adminToken()
    const addonId = installUserAddon(db, 'admin', CATALOG_URL, manifest('Cat', ['catalog'], [{ type: 'movie', id: 'top' }]), 0)
    return { app, token, addonId }
  }

  it('passes the catalog through for an installed addon, addressed by opaque id', async () => {
    const { app, token, addonId } = await setup()
    const res = await app.request(`/catalog?addon=${addonId}&type=movie&id=top`, authed(token))
    expect(res.status).toBe(200)
    expect(((await res.json()) as { metas: Array<{ name: string }> }).metas[0]!.name).toBe('Top Movie')
  })

  it('403s an unknown addon id and rejects addressing by transport URL', async () => {
    const { app, token } = await setup()
    expect((await app.request('/catalog?addon=not-an-installed-id&type=movie&id=top', authed(token))).status).toBe(403)
    // The URL is no longer a valid address — only the opaque id is.
    expect((await app.request(`/catalog?addon=${encodeURIComponent(CATALOG_URL)}&type=movie&id=top`, authed(token))).status).toBe(403)
  })

  it('enforces the extra-param count and length caps', async () => {
    const { app, token, addonId } = await setup()
    const many = Array.from({ length: 9 }, (_, i) => `k${i}=v`).join('&')
    expect((await app.request(`/catalog?addon=${addonId}&type=movie&id=top&${many}`, authed(token))).status).toBe(400)
    const longValue = 'x'.repeat(257)
    expect(
      (await app.request(`/catalog?addon=${addonId}&type=movie&id=top&genre=${longValue}`, authed(token))).status,
    ).toBe(400)
  })
})

describe('ownAddons=device', () => {
  // A request log, so a test can prove a personal addon was never fetched.
  const recording = (routes: Parameters<typeof mockResolveFetch>[0]) => {
    const asked: string[] = []
    const inner = mockResolveFetch(routes)
    const safeFetch = (async (input: Parameters<typeof fetch>[0], init?: RequestInit) => {
      asked.push(String(input))
      return inner(input, init)
    }) as typeof fetch
    return { asked, safeFetch }
  }

  const setup = async () => {
    const { asked, safeFetch } = recording({
      'https://global.test': {
        'stream/movie/tt1': { streams: [{ url: 'https://cdn.test/g.mp4' }] },
        'subtitles/movie/tt1': { subtitles: [{ id: 'g', url: 'https://cdn.test/g.srt', lang: 'eng' }] },
        'meta/movie/tt1': { meta: { id: 'tt1', type: 'movie', name: 'Global' } },
      },
      'https://own.test': {
        'stream/movie/tt1': { streams: [{ url: 'https://cdn.test/o.mp4' }] },
        'subtitles/movie/tt1': { subtitles: [{ id: 'o', url: 'https://cdn.test/o.srt', lang: 'eng' }] },
        'meta/movie/tt2': { meta: { id: 'tt2', type: 'movie', name: 'Own' } },
      },
    })
    const { app, db } = makeApp({ safeFetch })
    const token = await adminToken()
    const globalId = installGlobalAddon(db, 'https://global.test/manifest.json', manifest('Global', ['stream', 'subtitles', 'meta']), 0)
    installUserAddon(db, 'admin', 'https://own.test/manifest.json', manifest('Own', ['stream', 'subtitles', 'meta']), 0)
    return { app, token, asked, globalId }
  }
  const ownAsked = (asked: string[]) => asked.filter((url) => url.startsWith('https://own.test'))

  it('asks only the global addons for streams, subtitles, metas and the next episode', async () => {
    const { app, token, asked, globalId } = await setup()
    const streams = (await (await app.request('/streams?type=movie&videoId=tt1&ownAddons=device', authed(token))).json()) as {
      results: Array<{ addon: { id: string } }>
    }
    expect(streams.results.map((group) => group.addon.id)).toEqual([globalId])
    const subtitles = (await (await app.request('/subtitles?type=movie&videoId=tt1&ownAddons=device', authed(token))).json()) as {
      results: Array<{ addon: { id: string } }>
    }
    expect(subtitles.results.map((group) => group.addon.id)).toEqual([globalId])
    // Only the personal addon knows tt2: with it left out, nothing does.
    expect((await app.request('/meta?type=movie&id=tt2&ownAddons=device', authed(token))).status).toBe(404)
    expect((await app.request('/meta?type=movie&id=tt1&ownAddons=device', authed(token))).status).toBe(200)
    expect((await app.request('/next-episode?type=movie&metaId=tt2&videoId=tt2&ownAddons=device', authed(token))).status).toBe(404)
    expect(ownAsked(asked)).toEqual([])
  })

  it('still asks every addon when the app does not say so', async () => {
    const { app, token, asked } = await setup()
    const streams = (await (await app.request('/streams?type=movie&videoId=tt1', authed(token))).json()) as {
      results: unknown[]
    }
    expect(streams.results).toHaveLength(2)
    expect((await app.request('/meta?type=movie&id=tt2', authed(token))).status).toBe(200)
    expect(ownAsked(asked).length).toBeGreaterThan(0)
  })

  it('refuses any other value', async () => {
    const { app, token, asked } = await setup()
    for (const path of [
      '/streams?type=movie&videoId=tt1&ownAddons=server',
      '/subtitles?type=movie&videoId=tt1&ownAddons=',
      '/meta?type=movie&id=tt1&ownAddons=DEVICE',
      '/next-episode?type=movie&metaId=tt1&videoId=tt1&ownAddons=1',
    ]) {
      const res = await app.request(path, authed(token))
      expect(res.status, path).toBe(400)
      expect(await res.json()).toEqual({ error: 'ownAddons must be device' })
    }
    expect(asked).toEqual([])
  })
})
