import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';
import tailwindcss from '@tailwindcss/vite';

export default defineConfig({
  plugins: [preact(), tailwindcss()],
  server: {
    host: '127.0.0.1',
    port: 4281,
    strictPort: true,
    proxy: {
      '/rpc': {
        target: 'http://127.0.0.1:4280',
        changeOrigin: true,
        ws: true,
        rewrite: (path) => path.replace(/^\/rpc/, ''),
      },
    },
  },
});
