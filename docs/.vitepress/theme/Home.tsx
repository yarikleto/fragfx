// The home page. Its glass comes from ui/; everything else is plain markup styled in style.css.
import { withBase } from 'vitepress'
import { useEffect, useRef, useState, type RefObject } from 'react'
import { GlassButton } from '../../../ui/liquid-glass/glass-button'
import { GlassCard } from '../../../ui/liquid-glass/glass-card'
import { Downloads } from './Downloads'
import { GlassTabs } from '../../../ui/liquid-glass/glass-tabs'

const ORIGINAL = 'https://github.com/advancedfx/advancedfx'

const platforms = {
  macos: {
    label: 'macOS',
    status: 'Works today',
    text: 'Runs inside the native macOS build of CS:GO on Apple Silicon (with Rosetta) and Intel Macs. No virtual machine, no Wine.',
    link: { text: 'Install on macOS', href: '/guides/installation' },
  },
  linux: {
    label: 'Linux',
    status: 'Next',
    text: 'The Ubuntu version comes after macOS, including rendering demos on a server. It is not available yet.',
    link: { text: 'Read the plan', href: '/guides/hlae-on-macos-and-linux#platforms' },
  },
  windows: {
    label: 'Windows',
    status: 'Planned',
    text: 'Planned, so that the same commands and job files work everywhere. Until then, the original HLAE is the right tool on Windows.',
    link: { text: 'Get the original HLAE', href: ORIGINAL },
  },
}
type Platform = keyof typeof platforms

const features = [
  ['Every frame, recorded', 'Video with synchronized sound, in H.264 or ProRes. If your computer is slow, the game waits and the video stays smooth.', '/commands/afx_record'],
  ['Smooth camera paths', 'Store views along the demo and let the camera glide exactly through them. Save a path and play it again later.', '/desktop/guide#make-a-camera-flight'],
  ['Free camera', 'Fly through a demo with keyboard and mouse. A timeline and buttons in the app control the rest.', '/desktop/guide#studio'],
  ['Clean picture', 'Show the full HUD, only the kills of your player, or nothing at all. Mute the radio, the announcer and the music.', '/commands/afx_hud'],
  ['From kills to clips', 'Drop a demo into the app and click the kills you like. FragFX starts the game and records them all.', '/desktop/guide#choose-kills'],
  ['Your game stays as it is', 'No game files are changed. The game always starts with -insecure, for demos and movies only.', '/faq/#is-it-safe-for-my-account'],
]

const href = (path: string) => (path.startsWith('/') ? withBase(path) : path)

// Light around the clip in the colors of its current picture: a tiny copy of the video, blurred by the style.
function glow(canvas: HTMLCanvasElement, video: HTMLVideoElement) {
  const ctx = canvas.getContext('2d')!
  // The same part of the picture that `object-fit: cover` shows in the clip.
  const draw = (source: CanvasImageSource, width: number, height: number) => {
    const shape = video.clientWidth / video.clientHeight
    const w = Math.min(width, height * shape)
    const h = Math.min(height, width / shape)
    ctx.drawImage(source, (width - w) * 0.72, (height - h) / 2, w, h, 0, 0, canvas.width, canvas.height)
  }
  let request = 0
  let last = 0
  const follow = (now: number) => {
    if (now - last > 80) {
      last = now
      ctx.globalAlpha = 0.25 // blend into the picture before, so that the light changes softly
      draw(video, video.videoWidth, video.videoHeight)
    }
    request = video.requestVideoFrameCallback(follow)
  }
  const poster = new Image()
  poster.onload = () => {
    if (!last) draw(poster, poster.width, poster.height)
  }
  poster.src = video.poster
  if ('requestVideoFrameCallback' in video) request = video.requestVideoFrameCallback(follow)
  return () => {
    poster.onload = null
    if (request) video.cancelVideoFrameCallback(request)
  }
}

// A clip that was recorded with the tool, with a lens that floats over it.
function Clip({ light }: { light: RefObject<HTMLCanvasElement | null> }) {
  const video = useRef<HTMLVideoElement>(null)
  useEffect(() => glow(light.current!, video.current!), [light])
  useEffect(() => {
    if (matchMedia('(prefers-reduced-motion: reduce)').matches) return
    video.current!.muted = true // browsers only start silent videos by themselves
    video.current!.play().catch(() => {}) // the picture stays when the browser says no
  }, [])
  return (
    <div className="clip" aria-hidden="true">
      <video ref={video} src={withBase('/hero.mp4')} poster={withBase('/hero.jpg')} width="1280" height="640" muted loop playsInline />
      <div className="killfeed">
        <b className="t">you</b>
        <svg viewBox="0 0 64 20" width="48" height="15" fill="currentColor">
          <path d="M0 6h9l3-2h17l2 2h15V4h2v2h15v2H48v1H37l-1 2h-5l2 7h-6l-4-8h-3l-3 6h-5l2-6h-3L2 14H0z" />
        </svg>
        <b className="ct">them</b>
      </div>
      <div className="lens">
        <GlassCard surface="clear" live className="size-full rounded-full" />
      </div>
    </div>
  )
}

export function Home() {
  const light = useRef<HTMLCanvasElement>(null)
  const [platform, setPlatform] = useState<Platform>('macos')
  const shown = platforms[platform]
  return (
    <div className="home">
      <div className="stage">
        <canvas ref={light} className="light" width="64" height="32" aria-hidden="true" />
        <section className="hero dark">
          <Clip light={light} />
          <div className="title">
            <h1>Frag<span className="fx">FX</span></h1>
            <p className="tagline">Cinematic movies from CS:GO demos, on your own platform.</p>
            <p>
              An independent alternative to <a href={ORIGINAL}>HLAE (advancedfx)</a>. It runs natively on macOS today. Linux is
              next, and Windows is planned.
            </p>
            <div className="actions">
              <GlassButton asChild size="lg" material="tinted" className="bg-[#f0a32b] text-[#141c28]">
                <a href="#download">Download</a>
              </GlassButton>
              <GlassButton asChild size="lg">
                <a href={href('/guides/')}>Get started</a>
              </GlassButton>
            </div>
          </div>
        </section>
      </div>
      <p className="credit">Recorded on a Mac with FragFX. Slow motion and colors were added afterwards.</p>

      <section id="download">
        <h2>Desktop app or command line</h2>
        <Downloads />
      </section>

      <section className="platforms">
        <h2>One tool, three platforms</h2>
        <GlassTabs
          aria-label="Platform"
          size="lg"
          value={platform}
          onValueChange={setPlatform}
          options={(Object.keys(platforms) as Platform[]).map((value) => ({ value, label: platforms[value].label }))}
        />
        <div className="platform" aria-live="polite">
          <strong>{shown.status}</strong>
          <p>{shown.text}</p>
          <a href={href(shown.link.href)}>{shown.link.text}</a>
        </div>
      </section>

      <section>
        <h2>What it does</h2>
        <div className="features">
          {features.map(([title, text, link]) => (
            <GlassCard key={title} className="p-6">
              <h3><a href={href(link)}>{title}</a></h3>
              <p>{text}</p>
            </GlassCard>
          ))}
        </div>
      </section>

      <section className="origin">
        <h2>Why not just HLAE?</h2>
        <p>
          <a href={ORIGINAL}>HLAE</a> is the original, and it is great, but it is made for Windows. FragFX exists so that
          movie makers on macOS and Linux get a native tool too. As a separate project, it can also grow its own commands.
        </p>
        <p><a href={href('/guides/hlae-on-macos-and-linux')}>Read the whole story</a> or <a href={href('/guides/from-hlae')}>compare the commands</a>.</p>
      </section>
    </div>
  )
}
