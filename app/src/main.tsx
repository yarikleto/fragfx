import { GlassSurfaceProvider } from '@ui/liquid-glass/glass-surface'
import { createRoot } from 'react-dom/client'
import { App } from './App'
import './style.css'

createRoot(document.getElementById('root')!).render(
  <GlassSurfaceProvider surface="frosted">
    <App />
  </GlassSurfaceProvider>,
)
