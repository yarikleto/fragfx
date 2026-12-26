import tailwindcss from '@tailwindcss/vite'
import { fileURLToPath } from 'node:url'
import { defineConfig } from 'vite'
import { commands } from './commands'

const path = (relative: string) => fileURLToPath(new URL(relative, import.meta.url))

export default defineConfig({
  plugins: [tailwindcss(), commands()],
  esbuild: { jsx: 'automatic' },
  resolve: {
    alias: { '@ui': path('../ui') },
    // The glass in ui/ has no packages of its own.
    dedupe: ['react', 'react-dom', '@ui-sdk/core', '@ui-sdk/react'],
  },
  server: { port: 5199, strictPort: true, fs: { allow: ['..'] } },
  build: { outDir: path('../build/app'), emptyOutDir: true, target: 'safari15', chunkSizeWarningLimit: 1000 },
})
