// The two ways to use FragFX, for the home page and the download page. Most people want the app.
import { withBase } from 'vitepress'
import { GlassButton } from '../../../ui/liquid-glass/glass-button'
import { GlassCard } from '../../../ui/liquid-glass/glass-card'

const RELEASE = 'https://github.com/yarikleto/fragfx/releases/latest/download'

export const Downloads = () => (
  <div className="downloads">
    <GlassCard className="p-7">
      <h3>Desktop App</h3>
      <p>For video editors. Start CS:GO, render your clips and drag them into your editing program.</p>
      <GlassButton asChild size="lg" material="tinted" className="bg-[#f0a32b] text-[#141c28]">
        <a href={`${RELEASE}/FragFX-macos.dmg`}>Download for macOS</a>
      </GlassButton>
      <p className="small">FragFX-macos.dmg, for Apple Silicon and Intel. It is new and still experimental.</p>
      <a href={withBase('/desktop/')}>Show me how to install it</a>
    </GlassCard>
    <GlassCard className="p-7">
      <h3>Command Line (CLI)</h3>
      <p>For advanced users. The same tool without a window, for Terminal and for your own scripts.</p>
      <pre tabIndex={0}><code>{'brew tap yarikleto/fragfx https://github.com/yarikleto/fragfx\nbrew install yarikleto/fragfx/fragfx'}</code></pre>
      <p className="small">With Homebrew, for Apple Silicon and Intel. Not needed for the app.</p>
      <a href={withBase('/cli/')}>Install the CLI</a>
    </GlassCard>
  </div>
)
