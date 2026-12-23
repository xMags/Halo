/**
 * Playback rules for the development server: a stand-in for a server that
 * limits plays and simultaneous screens, so the apps' counters and cards can
 * be exercised. This API has no such rules of its own.
 *
 *   --plays <n>    different titles a month through the server's sources
 *   --screens <n>  devices playing at once
 *
 * Another device is imitated with `POST /dev/other-screen` (`?stop` ends it).
 */

const PLAY_PATH = '/dev/play/'
const OTHER_SCREEN_PATH = '/dev/other-screen'
const OTHER_SCREEN = { id: 'other-screen', device: 'Living room TV' }
const REPORT_EVERY_SECONDS = 5

export interface FixtureRules {
  plays: number | null
  screens: number | null
}

interface Notice {
  kind: 'plays' | 'screens'
  title: string
  text: string
  label: string
  actions: { kind: string; label: string; screenId: string }[]
}

interface FixtureStream {
  url?: string
}

type Handler = (request: Request) => Response | Promise<Response>

/** `next` behind the rules; without any, `next` itself. */
export function withFixtureRules(rules: FixtureRules, next: Handler): Handler {
  if (rules.plays === null && rules.screens === null) return next
  const played = new Set<string>()
  let isOtherPlaying = false

  const playsNotice = (titleId: string): Notice | null => {
    if (rules.plays === null || played.has(titleId) || played.size < rules.plays) return null
    return {
      kind: 'plays',
      title: `You've used this month's ${rules.plays} plays`,
      text: `More on ${nextMonthStart().label}. Anything you opened this month still plays.`,
      label: `Back on ${nextMonthStart().label}`,
      actions: [],
    }
  }

  const screensNotice = (positionSec: number | null): Notice | null => {
    if (rules.screens === null || !isOtherPlaying) return null
    return {
      kind: 'screens',
      title: `${positionSec === null ? 'Playing' : 'Now playing'} on ${OTHER_SCREEN.device}`,
      text: positionSec === null
        ? `Your plan plays on ${rules.screens} screen at a time`
        : `Your place is saved at ${Math.floor(positionSec / 60)}:${String(Math.floor(positionSec % 60)).padStart(2, '0')}`,
      label: 'Playing elsewhere',
      actions: [{ kind: 'take_over', label: 'Watch here instead', screenId: OTHER_SCREEN.id }],
    }
  }

  const allowance = (titleId: string | null) => {
    const left = rules.plays === null ? 0 : Math.max(0, rules.plays - played.size)
    const nextMonth = nextMonthStart()
    return {
      meter: rules.plays === null ? null : {
        text: left === 0 ? `You've used this month's ${rules.plays} plays` : `${left} of ${rules.plays} plays left this month`,
        detail: `More on ${nextMonth.label}`,
        limit: rules.plays,
        remaining: left,
        tone: left === 0 ? 'empty' : left === 1 ? 'low' : 'normal',
      },
      notice: titleId === null ? null : playsNotice(titleId),
      refreshAt: rules.plays === null ? null : nextMonth.at,
    }
  }

  /** An episode the plan holds back is named, without a stream to play it from. */
  const nextEpisode = (answer: Record<string, unknown>, playLinks: string): Record<string, unknown> => {
    const titleId = (answer.video as { id?: string } | null)?.id ?? ''
    const notice = playsNotice(titleId)
    if (notice) return { ...answer, stream: null, notice }
    const stream = answer.stream as FixtureStream | null
    return { ...answer, stream: stream && throughPlayLink(stream, playLinks, titleId) }
  }

  const playback = async (request: Request, playLinks: string) => {
    const body = (await request.json()) as { link: string; state: string; takeOver?: string; positionSec?: number }
    const verdict = (notice: Notice | null) =>
      Response.json({ allowed: notice === null, notice, reportEverySeconds: rules.screens === null ? null : REPORT_EVERY_SECONDS })
    console.log(`playback ${body.state}${body.takeOver ? ' (take over)' : ''} at ${Math.round(body.positionSec ?? 0)} s`)
    if (body.state === 'stopped') return verdict(null)
    if (body.takeOver === OTHER_SCREEN.id) isOtherPlaying = false
    const isStart = body.state === 'start'
    const spent = isStart ? playsNotice(titleOf(body.link.slice(playLinks.length))) : null
    return verdict(spent ?? screensNotice(isStart ? null : body.positionSec ?? 0))
  }

  return async (request) => {
    const url = new URL(request.url)
    const playLinks = `${url.origin}${PLAY_PATH}`

    if (url.pathname === OTHER_SCREEN_PATH) {
      isOtherPlaying = !url.searchParams.has('stop')
      return Response.json({ playing: isOtherPlaying })
    }
    if (url.pathname.startsWith(PLAY_PATH)) {
      const titleId = titleOf(url.pathname.slice(PLAY_PATH.length))
      if (playsNotice(titleId)) return Response.json({ error: 'no plays left' }, { status: 403 })
      played.add(titleId)
      return Response.redirect(url.searchParams.get('to')!, 302)
    }
    if (url.pathname === '/allowance') return Response.json(allowance(url.searchParams.get('videoId')))
    if (url.pathname === '/playback') return playback(request, playLinks)
    if (url.pathname === '/streams') {
      const titleId = url.searchParams.get('videoId') ?? ''
      const notice = playsNotice(titleId)
      if (notice) {
        return Response.json({ error: `${notice.title}.`, code: 'plan_limit_reached', notice }, { status: 403 })
      }
      return mapJson(await next(request), (answer) => throughPlayLinks(answer, playLinks, titleId))
    }
    if (url.pathname === '/next-episode') {
      return mapJson(await next(request), (answer) => nextEpisode(answer, playLinks))
    }
    if (url.pathname === '/capabilities') {
      return mapJson(await next(request), (answer) => ({ ...answer, playbackRules: true, playLinks }))
    }
    return next(request)
  }
}

function nextMonthStart(): { at: number; label: string } {
  const today = new Date()
  const start = new Date(today.getFullYear(), today.getMonth() + 1, 1)
  return { at: start.getTime(), label: start.toLocaleDateString('en-GB', { day: 'numeric', month: 'long' }) }
}

function titleOf(path: string): string {
  return decodeURIComponent(path.split('?')[0]!.split('/')[0]!)
}

async function mapJson(
  response: Response,
  change: (answer: Record<string, unknown>) => Record<string, unknown>,
): Promise<Response> {
  if (!response.ok) return response
  return Response.json(change((await response.json()) as Record<string, unknown>))
}

/** Every stream's address behind this server's own link, which counts the play. */
function throughPlayLinks(answer: Record<string, unknown>, playLinks: string, titleId: string): Record<string, unknown> {
  const results = (answer.results as { streams: FixtureStream[] }[]).map((group) => ({
    ...group,
    streams: group.streams.map((stream) => throughPlayLink(stream, playLinks, titleId)),
  }))
  return { ...answer, results }
}

function throughPlayLink(stream: FixtureStream, playLinks: string, titleId: string): FixtureStream {
  if (!stream.url) return stream
  return { ...stream, url: `${playLinks}${encodeURIComponent(titleId)}/video?to=${encodeURIComponent(stream.url)}` }
}
