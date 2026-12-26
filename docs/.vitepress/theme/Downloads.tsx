// The two ways to use FragFX, for the home page and the download page. Most people want the app.
import { withBase } from 'vitepress'
import { GlassButton } from '../../../ui/liquid-glass/glass-button'
import { GlassCard } from '../../../ui/liquid-glass/glass-card'
import { dmg, dmgAddress } from '../release.js'

export const Downloads = () => (
  <div className="downloads">
    <GlassCard className="p-7">
      <h3>Desktop App</h3>
      <p>For video editors. Drop in a demo, choose the kills, and drag the finished clips into your editing program.</p>
      <p className="unverified">
        <strong>Unverified build.</strong> Apple has not signed or checked this app, so macOS blocks it until you allow it.{' '}
        <a href={withBase('/guides/installation#why-does-macos-warn-me')}>Why, and what else you can do</a>
      </p>
      <GlassButton asChild size="lg" material="tinted" className="bg-[#f0a32b] text-[#141c28]">
        <a href={dmgAddress}>Download for macOS</a>
      </GlassButton>
      <p className="small">{dmg}, for Apple Silicon and Intel. It is new and still experimental.</p>
      <a href={withBase('/desktop/')}>Show me how to install it</a>
    </GlassCard>
    <GlassCard className="p-7">
      <h3>Command Line (CLI)</h3>
      <p>For advanced users. The same tool without a window, for Terminal and for your own scripts.</p>
      <pre tabIndex={0}><code>{'brew tap yarikleto/fragfx https://github.com/yarikleto/fragfx\nbrew install yarikleto/fragfx/fragfx'}</code></pre>
      <p className="small">With Homebrew, for Apple Silicon and Intel. macOS does not block it. Not needed for the app.</p>
      <a href={withBase('/cli/')}>Install the CLI</a>
    </GlassCard>
  </div>
)
